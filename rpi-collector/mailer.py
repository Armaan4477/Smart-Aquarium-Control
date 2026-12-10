import smtplib
import datetime
import logging
import socket
import threading
import time
from email.mime.multipart import MIMEMultipart
from email.mime.text import MIMEText
from email.mime.application import MIMEApplication
import config
import db

log = logging.getLogger(__name__)

# ── Internet connectivity check ─────────────────────────────────────────────

def _check_internet(host: str = "8.8.8.8", port: int = 53, timeout: float = 3.0) -> bool:
    """Return True if we can reach the internet (DNS via TCP to Google's resolver)."""
    try:
        socket.setdefaulttimeout(timeout)
        socket.socket(socket.AF_INET, socket.SOCK_STREAM).connect((host, port))
        return True
    except OSError:
        return False


# ── Pending-email queue (used when internet is unavailable at send time) ────

_pending_lock: threading.Lock = threading.Lock()
_pending_queue: list[dict] = []   # each entry: {subject, plain, html, attachment_bytes, attachment_name}


def _enqueue(subject: str, body_plain: str, body_html: str,
             attachment_bytes: bytes | None, attachment_name: str) -> None:
    """Add an email to the pending queue to be sent once internet is available."""
    with _pending_lock:
        _pending_queue.append({
            "subject": subject,
            "body_plain": body_plain,
            "body_html": body_html,
            "attachment_bytes": attachment_bytes,
            "attachment_name": attachment_name,
        })
    log.info("Email queued (no internet): %s  [queue length=%d]", subject, len(_pending_queue))


def _retry_pending() -> None:
    """Background loop: drain the pending queue as soon as internet is available."""
    while True:
        time.sleep(15)  # check every 15 s
        with _pending_lock:
            if not _pending_queue:
                continue
            if not _check_internet():
                log.debug("Internet still unavailable — %d email(s) remain queued.", len(_pending_queue))
                continue
            # Internet is back — send all queued emails
            log.info("Internet restored. Sending %d queued email(s).", len(_pending_queue))
            to_send = list(_pending_queue)
            _pending_queue.clear()

        for item in to_send:
            _send_now(
                item["subject"],
                item["body_plain"],
                item["body_html"],
                item["attachment_bytes"],
                item["attachment_name"],
            )


# Start the retry thread at module load (daemon so it dies with the process)
_retry_thread = threading.Thread(target=_retry_pending, name="mailer_retry", daemon=True)
_retry_thread.start()


# ── Notification mode & preference management ──────────────────────────────

def get_email_mode() -> str:
    """Return the active notification mode: 'all', 'alerts_only', 'off', or 'custom'."""
    stored_mode = db.get_state("email_mode")
    if stored_mode in ("all", "alerts_only", "off", "custom"):
        return stored_mode

    # Migrate from legacy email_enabled if email_mode is not yet recorded
    legacy_enabled = db.get_state("email_enabled")
    if legacy_enabled is not None:
        return "off" if legacy_enabled == "0" else "all"

    return getattr(config, "DEFAULT_EMAIL_MODE", "all")


def get_email_preferences() -> dict:
    """Return enabled categories based on the current mode and stored state."""
    mode = get_email_mode()
    if mode == "off":
        return {"status_checks": False, "errors": False, "offline": False}
    elif mode == "alerts_only":
        return {"status_checks": False, "errors": True, "offline": True}
    elif mode == "all":
        return {"status_checks": True, "errors": True, "offline": True}
    else:  # custom
        return {
            "status_checks": db.get_state("email_pref_status", "1") == "1",
            "errors": db.get_state("email_pref_errors", "1") == "1",
            "offline": db.get_state("email_pref_offline", "1") == "1",
        }


def set_email_mode(mode: str) -> None:
    """Set the notification mode ('all', 'alerts_only', 'off', or 'custom')."""
    if mode not in ("all", "alerts_only", "off", "custom"):
        mode = "all"

    db.set_state("email_mode", mode)
    db.set_state("email_enabled", "0" if mode == "off" else "1")

    if mode == "all":
        db.set_state("email_pref_status", "1")
        db.set_state("email_pref_errors", "1")
        db.set_state("email_pref_offline", "1")
    elif mode == "alerts_only":
        db.set_state("email_pref_status", "0")
        db.set_state("email_pref_errors", "1")
        db.set_state("email_pref_offline", "1")
    elif mode == "off":
        db.set_state("email_pref_status", "0")
        db.set_state("email_pref_errors", "0")
        db.set_state("email_pref_offline", "0")
    log.info("Email notification mode updated to: %s", mode)


def set_email_preferences(status_checks=None, errors=None, offline=None) -> None:
    """Update granular categories and automatically resolve the mode."""
    prefs = get_email_preferences()
    if status_checks is not None:
        prefs["status_checks"] = bool(status_checks)
    if errors is not None:
        prefs["errors"] = bool(errors)
    if offline is not None:
        prefs["offline"] = bool(offline)

    # Resolve mode based on selection
    if not prefs["status_checks"] and not prefs["errors"] and not prefs["offline"]:
        resolved_mode = "off"
    elif not prefs["status_checks"] and prefs["errors"] and prefs["offline"]:
        resolved_mode = "alerts_only"
    elif prefs["status_checks"] and prefs["errors"] and prefs["offline"]:
        resolved_mode = "all"
    else:
        resolved_mode = "custom"

    db.set_state("email_pref_status", "1" if prefs["status_checks"] else "0")
    db.set_state("email_pref_errors", "1" if prefs["errors"] else "0")
    db.set_state("email_pref_offline", "1" if prefs["offline"] else "0")
    db.set_state("email_mode", resolved_mode)
    db.set_state("email_enabled", "0" if resolved_mode == "off" else "1")
    log.info("Email preferences updated: %s (mode=%s)", prefs, resolved_mode)


def is_status_check_enabled() -> bool:
    return get_email_preferences()["status_checks"]


def is_error_alerts_enabled() -> bool:
    return get_email_preferences()["errors"]


def is_offline_alerts_enabled() -> bool:
    return get_email_preferences()["offline"]


def get_status_check_interval() -> int:
    """Return the status check email interval in minutes (5..1440, default 90)."""
    raw = db.get_state("email_interval_minutes")
    if raw is None:
        return getattr(config, "DEFAULT_EMAIL_INTERVAL_MINUTES", 90)
    try:
        val = int(raw)
        return max(5, min(1440, val))
    except (ValueError, TypeError):
        return 90


def set_status_check_interval(minutes: int | str) -> int:
    """Persist status check email interval in minutes (5..1440) to database."""
    try:
        val = max(5, min(1440, int(minutes)))
    except (ValueError, TypeError):
        val = 90
    db.set_state("email_interval_minutes", str(val))
    log.info("Email status check interval updated to: %d minutes", val)
    return val


# ── shared helpers ─────────────────────────────────────────────────────────

def _now_str() -> str:
    return datetime.datetime.now().astimezone().strftime("%d %b %Y, %H:%M:%S %Z")


def get_smtp_config() -> dict:
    """Return active SMTP configuration, reading from DB state first with config.py fallbacks."""
    host = db.get_state("smtp_host")
    if host is None:
        host = getattr(config, "DEFAULT_SMTP_HOST", "smtp.gmail.com")

    port_val = db.get_state("smtp_port")
    if port_val is None:
        port_val = getattr(config, "DEFAULT_SMTP_PORT", 465)
    try:
        port = int(port_val)
    except (ValueError, TypeError):
        port = 465

    # Credentials have no meaningful default — always read from DB only
    sender   = db.get_state("smtp_sender",   "") or ""
    password = db.get_state("smtp_password", "") or ""
    recipient = db.get_state("smtp_recipient", "") or ""

    subject = db.get_state("smtp_subject")
    if subject is None:
        subject = getattr(config, "DEFAULT_SMTP_SUBJECT", "Aquarium Control Logs")

    return {
        "smtp_host": host,
        "smtp_port": port,
        "smtp_sender": sender,
        "smtp_password": password,
        "smtp_recipient": recipient,
        "smtp_subject": subject,
    }


def set_smtp_config(
    smtp_host: str | None = None,
    smtp_port: int | str | None = None,
    smtp_sender: str | None = None,
    smtp_password: str | None = None,
    smtp_recipient: str | None = None,
    smtp_subject: str | None = None,
) -> dict:
    """Persist SMTP configuration to the database."""
    if smtp_host is not None:
        db.set_state("smtp_host", str(smtp_host).strip())
    if smtp_port is not None:
        try:
            db.set_state("smtp_port", str(int(smtp_port)))
        except (ValueError, TypeError):
            pass
    if smtp_sender is not None:
        db.set_state("smtp_sender", str(smtp_sender).strip())
    if smtp_password is not None and str(smtp_password).strip() != "":
        db.set_state("smtp_password", str(smtp_password).strip())
    if smtp_recipient is not None:
        db.set_state("smtp_recipient", str(smtp_recipient).strip())
    if smtp_subject is not None:
        db.set_state("smtp_subject", str(smtp_subject).strip())

    log.info("SMTP configuration updated in database.")
    return get_smtp_config()


def _send_now(subject: str, body_plain: str, body_html: str, attachment_bytes: bytes | None = None,
              attachment_name: str = "logs.txt", bypass_enabled_check: bool = False) -> None:
    """Low-level helper that builds and sends a MIME email (no internet check)."""
    if not bypass_enabled_check and get_email_mode() == "off":
        log.info("Email notifications disabled. Skipping email: %s", subject)
        return

    smtp = get_smtp_config()
    sender = smtp["smtp_sender"]
    password = smtp["smtp_password"]
    recipient = smtp["smtp_recipient"]

    if not sender or not password:
        log.warning("Email not sent: Missing SMTP sender credentials — configure them in System Settings.")
        raise ValueError("Missing sender email or app password")
    if not recipient:
        log.warning("Email not sent: Missing recipient email — configure it in System Settings.")
        raise ValueError("Missing recipient email")

    msg = MIMEMultipart("mixed")
    msg["Subject"] = subject
    msg["From"] = f"Aquarium Control <{sender}>"
    msg["To"] = f"User <{recipient}>"

    # Attach plain + HTML as an "alternative" part
    alt = MIMEMultipart("alternative")
    alt.attach(MIMEText(body_plain, "plain", "utf-8"))
    alt.attach(MIMEText(body_html,  "html",  "utf-8"))
    msg.attach(alt)

    if attachment_bytes is not None:
        part = MIMEApplication(attachment_bytes, Name=attachment_name)
        part["Content-Disposition"] = f'attachment; filename="{attachment_name}"'
        msg.attach(part)

    host = smtp["smtp_host"]
    port = smtp["smtp_port"]
    log.info("Sending email via %s:%s to %s: %s", host, port, recipient, subject)
    server = None
    try:
        if port == 465:
            server = smtplib.SMTP_SSL(host, port, timeout=10)
        else:
            server = smtplib.SMTP(host, port, timeout=10)
            server.ehlo()
            server.starttls()
            server.ehlo()
        server.login(sender, password)
        server.send_message(msg)
        log.info("Email sent successfully.")
    except Exception as exc:
        log.error("Failed to send email: %s", exc)
        raise
    finally:
        if server is not None:
            try:
                server.quit()
            except Exception:
                pass


def _send(subject: str, body_plain: str, body_html: str, attachment_bytes: bytes | None = None,
          attachment_name: str = "logs.txt", bypass_enabled_check: bool = False) -> None:
    """Send an email, queuing it if internet is currently unavailable."""
    if not bypass_enabled_check and get_email_mode() == "off":
        log.info("Email notifications disabled. Skipping queue/send for: %s", subject)
        return

    if _check_internet():
        try:
            _send_now(subject, body_plain, body_html, attachment_bytes, attachment_name, bypass_enabled_check)
        except Exception:
            pass
    else:
        _enqueue(subject, body_plain, body_html, attachment_bytes, attachment_name)


# ── CSS / base template ────────────────────────────────────────────────────

_BASE_STYLE = """
  /* ── Reset ── */
  body, table, td, p, a { -webkit-text-size-adjust:100%; -ms-text-size-adjust:100%; }
  body { margin:0; padding:0; background:#0a1628;
         font-family:'Segoe UI',Helvetica,Arial,sans-serif; color:#cbd5e1; }
  /* ── Outer centering shell ── */
  .email-shell { width:100%; background:#0a1628; }
  /* ── Card ── */
  .wrapper { width:100%; max-width:620px; margin:0 auto;
             background:#0f2040; border-radius:16px;
             overflow:hidden; box-shadow:0 8px 32px rgba(0,0,0,0.5); }
  /* ── Header ── */
  .header { padding:28px 32px 24px;
            background:linear-gradient(135deg,#0e3460 0%,#1a5276 100%);
            border-bottom:1px solid #1e3a5f; }
  .header h1 { margin:8px 0 4px; font-size:20px; font-weight:700;
               color:#e0f2fe; letter-spacing:0.3px; }
  .header p  { margin:0; font-size:13px; color:#94a3b8; }
  /* ── Badges ── */
  .badge { display:inline-block; padding:4px 12px; border-radius:99px;
           font-size:12px; font-weight:600; margin-top:10px; }
  .badge-ok     { background:#0d3321; color:#4ade80; border:1px solid #166534; }
  .badge-warn   { background:#3b1f00; color:#fbbf24; border:1px solid #92400e; }
  .badge-error  { background:#3b0a0a; color:#f87171; border:1px solid #991b1b; }
  .badge-offline{ background:#1e1b4b; color:#a5b4fc; border:1px solid #3730a3; }
  /* ── Sections ── */
  .section { padding:24px 32px; border-bottom:1px solid #1e3a5f; }
  .section:last-child { border-bottom:none; }
  .section-title { font-size:11px; font-weight:700; letter-spacing:1.2px;
                   text-transform:uppercase; color:#64748b; margin-bottom:14px; }
  /* ── Data grid (table-based for email safety) ── */
  .grid { display:table; width:100%; border-collapse:collapse; }
  .row  { display:table-row; }
  .cell-label { display:table-cell; padding:7px 12px 7px 0; font-size:13px;
                color:#64748b; width:45%; vertical-align:middle; }
  .cell-value { display:table-cell; padding:7px 0; font-size:13px;
                color:#e2e8f0; font-weight:600; vertical-align:middle; }
  /* ── Pills ── */
  .pill { display:inline-block; padding:2px 10px; border-radius:99px;
          font-size:12px; font-weight:600; }
  .pill-on      { background:#0d3321; color:#4ade80; }
  .pill-off     { background:#1e293b; color:#64748b; }
  .pill-active  { background:#1c1917; color:#fb923c; }
  .pill-inactive{ background:#1e293b; color:#64748b; }
  .pill-error   { background:#3b0a0a; color:#f87171; }
  .pill-ok      { background:#0d3321; color:#4ade80; }
  /* ── Temperature display ── */
  .temp-big   { font-size:32px; font-weight:800; color:#38bdf8; }
  .temp-unit  { font-size:16px; color:#7dd3fc; }
  .temp-row   { display:inline-block; margin-right:24px; text-align:center; }
  .temp-label { font-size:11px; color:#64748b; margin-top:2px; }
  /* ── Attachment notice ── */
  .attach-notice { background:#081428; border:1px solid #1e3a5f; border-radius:8px;
                   padding:14px 18px; display:flex; align-items:center; gap:12px; }
  .attach-text { font-size:13px; color:#94a3b8; line-height:1.6; }
  .attach-text strong { color:#e2e8f0; }
  /* ── Footer ── */
  .footer { padding:18px 32px; background:#081428;
            text-align:center; font-size:11px; color:#334155; }
  /* ── Responsive: full-width card on small screens ── */
  @media only screen and (max-width:660px) {
    .email-shell { padding:0 !important; }
    .wrapper     { border-radius:0 !important; }
    .header,
    .section,
    .footer      { padding-left:20px !important; padding-right:20px !important; }
    .temp-big    { font-size:26px !important; }
  }
"""


def _html_wrap(header_html: str, content_html: str, footer_note: str = "") -> str:
    """Wrap content in the base email shell."""
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Aquarium Control</title>
  <style>{_BASE_STYLE}</style>
</head>
<body>
  <!-- Outer shell centres the card on desktop; collapses to full-width on mobile -->
  <table class="email-shell" cellpadding="0" cellspacing="0" role="presentation"
         style="width:100%;background:#0a1628;padding:32px 16px;">
    <tr><td align="center">
      <div class="wrapper">
        {header_html}
        {content_html}
        <div class="footer">
          Smart Aquarium Control System &nbsp;·&nbsp; Automated notification
          {"&nbsp;·&nbsp; " + footer_note if footer_note else ""}
        </div>
      </div>
    </td></tr>
  </table>
</body>
</html>"""


# ── send_email_report ──────────────────────────────────────────────────────

def send_email_report(trigger: str, status_data: dict) -> None:
    """Constructs and sends the styled HTML status-report email."""
    is_status_check = (trigger == "Status Check")

    if is_status_check:
        if not is_status_check_enabled():
            log.info("Periodic Status Check email skipped (disabled by email mode: %s).", get_email_mode())
            return
    else:
        if not is_error_alerts_enabled():
            log.info("Error alert email skipped (disabled by email mode: %s, trigger: %s).", get_email_mode(), trigger)
            return

    # ── Fetch logs ──
    log_entries: list[str] = []
    try:
        with db.get_conn() as conn:
            cursor = conn.execute(
                "SELECT esp32_time, message FROM log_entries ORDER BY id DESC LIMIT 40"
            )
            for row in reversed(cursor.fetchall()):
                esp32_time, message = row
                log_entries.append(f"[{esp32_time}] {message}")
    except Exception as exc:
        log.error("Failed to fetch logs for email: %s", exc)
        log_entries.append("Failed to load logs.")

    logs_text = "\n".join(log_entries)

    # ── Extract fields ──
    now_str     = _now_str()
    internal_c  = status_data.get("internal_c")
    external_c  = status_data.get("external_c")
    int_enabled = bool(status_data.get("internal_enabled", True))
    ext_enabled = bool(status_data.get("external_enabled", True))
    active_errs = int(status_data.get("active_errors", 0))

    int_temp_str = "Disabled" if not int_enabled else ("--" if (active_errs & (1 << 2)) else (f"{internal_c:.1f}" if internal_c is not None else "--"))
    ext_temp_str = "Disabled" if not ext_enabled else ("--" if (active_errs & (1 << 3)) else (f"{external_c:.1f}" if external_c is not None else "--"))
    int_unit_html = '<span class="temp-unit"> °C</span>' if int_enabled else ''
    ext_unit_html = '<span class="temp-unit"> °C</span>' if ext_enabled else ''
    int_plain_val = f"{int_temp_str} °C" if int_enabled else "Disabled"
    ext_plain_val = f"{ext_temp_str} °C" if ext_enabled else "Disabled"

    relay1       = "ON"     if status_data.get("relay1")         else "OFF"
    relay2       = "ON"     if status_data.get("relay2")         else "OFF"
    relay3       = "ON"     if status_data.get("relay3")         else "OFF"
    override1    = "Active" if status_data.get("override1")      else "Inactive"
    override2    = "Active" if status_data.get("override2")      else "Inactive"
    ack_errs     = int(status_data.get("acknowledged_errors", 0))
    has_error    = active_errs > 0
    uptime_days  = status_data.get("uptime_days",    0)
    uptime_secs  = status_data.get("uptime_seconds", 0)
    uptime_hours = uptime_secs // 3600
    uptime_mins  = (uptime_secs % 3600) // 60

    error_label  = "Error Present" if has_error else "No Errors"
    badge_cls    = "badge-error"   if has_error else "badge-ok"

    def relay_pill(val: str) -> str:
        cls = "pill-on" if val == "ON" else "pill-off"
        return f'<span class="pill {cls}">{val}</span>'

    def override_pill(val: str) -> str:
        cls = "pill-active" if val == "Active" else "pill-inactive"
        return f'<span class="pill {cls}">{val}</span>'

    error_pill = (f'<span class="pill pill-error">{error_label}</span>'
                  if has_error else
                  f'<span class="pill pill-ok">{error_label}</span>')

    temp_flags = []
    if not int_enabled:
        temp_flags.append('<span class="pill pill-off">Water Disabled</span>')
    elif active_errs & (1 << 2):
        temp_flags.append('<span class="pill pill-error">Water Sensor Error</span>')
    if not ext_enabled:
        temp_flags.append('<span class="pill pill-off">Ambient Disabled</span>')
    elif active_errs & (1 << 3):
        temp_flags.append('<span class="pill pill-error">Ambient Sensor Error</span>')
    temp_flags_html = " ".join(temp_flags) if temp_flags else '<span class="pill pill-ok">Sensors OK</span>'

    # ── HTML body ──
    header_html = f"""
    <div class="header">
      <h1>Aquarium Control System</h1>
      <p>Status Report &nbsp;·&nbsp; {now_str}</p>
      <span class="badge {badge_cls}">{trigger}</span>
    </div>"""

    content_html = f"""
    <div class="section">
      <div class="section-title">Temperatures</div>
      <div style="text-align:center">
        <div class="temp-row">
          <div class="temp-big">{int_temp_str}{int_unit_html}</div>
          <div class="temp-label">Water</div>
        </div>
        <div class="temp-row">
          <div class="temp-big">{ext_temp_str}{ext_unit_html}</div>
          <div class="temp-label">Ambient</div>
        </div>
      </div>
      <div style="margin-top:12px;text-align:center">{temp_flags_html}</div>
    </div>

    <div class="section">
      <div class="section-title">Relays &amp; Overrides</div>
      <div class="grid">
        <div class="row">
          <div class="cell-label">Relay 1 (WaveMaker)</div>
          <div class="cell-value">{relay_pill(relay1)}</div>
        </div>
        <div class="row">
          <div class="cell-label">Relay 2 (Light)</div>
          <div class="cell-value">{relay_pill(relay2)}</div>
        </div>
        <div class="row">
          <div class="cell-label">Relay 3 (Air Pump)</div>
          <div class="cell-value">{relay_pill(relay3)}</div>
        </div>
        <div class="row">
          <div class="cell-label">Override 1</div>
          <div class="cell-value">{override_pill(override1)}</div>
        </div>
        <div class="row">
          <div class="cell-label">Override 2</div>
          <div class="cell-value">{override_pill(override2)}</div>
        </div>
      </div>
    </div>

    <div class="section">
      <div class="section-title">System Health</div>
      <div class="grid">
        <div class="row">
          <div class="cell-label">Error Status</div>
          <div class="cell-value">{error_pill}</div>
        </div>
        <div class="row">
          <div class="cell-label">Total Active Errors</div>
          <div class="cell-value">{bin(active_errs).count('1')}</div>
        </div>
        <div class="row">
          <div class="cell-label">Total Acknowledged Errors</div>
          <div class="cell-value">{bin(ack_errs).count('1')}</div>
        </div>
        <div class="row">
          <div class="cell-label">ESP32 Uptime</div>
          <div class="cell-value">{uptime_days}d {uptime_hours}h {uptime_mins}m</div>
        </div>
      </div>
    </div>

    <div class="section">
      <div class="section-title">System Logs</div>
      <div class="attach-notice">
        <div class="attach-text">
          <strong>logs.txt</strong> is attached to this email.<br>
          It contains the latest 40 log entries from the ESP32 in chronological order.
        </div>
      </div>
    </div>"""

    html = _html_wrap(header_html, content_html)

    # ── Plain-text fallback ──
    plain = (
        f"Aquarium Control System Report\n"
        f"Event: {trigger}\n"
        f"Timestamp: {now_str}\n\n"
        f"System Status:\n"
        f"  Water Temperature    : {int_plain_val}\n"
        f"  Ambient Temperature  : {ext_plain_val}\n"
        f"  Relay 1 (WaveMaker)  : {relay1}\n"
        f"  Relay 2 (Light)      : {relay2}\n"
        f"  Relay 3 (Air Pump)   : {relay3}\n"
        f"  Override 1           : {override1}\n"
        f"  Override 2           : {override2}\n"
        f"  Error Status         : {error_label}\n"
        f"  Uptime               : {uptime_days}d {uptime_hours}h {uptime_mins}m\n\n"
        f"Full logs are attached as logs.txt"
    )

    subject = f"{get_smtp_config()['smtp_subject']} – {trigger}"
    _send(subject, plain, html, logs_text.encode("utf-8"), "logs.txt")


# ── send_offline_email ─────────────────────────────────────────────────────

def send_offline_email() -> None:
    """Sends a styled alert email when the ESP32 goes offline."""
    if not is_offline_alerts_enabled():
        log.info("ESP32 Offline alert email skipped (disabled by email mode: %s).", get_email_mode())
        return

    now_str = _now_str()

    header_html = f"""
    <div class="header">
      <h1>Aquarium Control System</h1>
      <p>Connectivity Alert &nbsp;·&nbsp; {now_str}</p>
      <span class="badge badge-offline">ESP32 Offline</span>
    </div>"""

    content_html = f"""
    <div class="section">
      <div class="section-title">Alert Details</div>
      <div class="grid">
        <div class="row">
          <div class="cell-label">Event</div>
          <div class="cell-value" style="color:#a5b4fc;font-weight:700;">ESP32 Offline</div>
        </div>
        <div class="row">
          <div class="cell-label">Detected at</div>
          <div class="cell-value">{now_str}</div>
        </div>
        <div class="row">
          <div class="cell-label">Missed pings</div>
          <div class="cell-value">3 consecutive (≈ 30 s)</div>
        </div>
      </div>
    </div>
    <div class="section" style="text-align:center;padding:32px;">
      <div style="font-size:15px;color:#94a3b8;line-height:1.7;">
        The Aquarium Control System (ESP32) has stopped responding.<br>
        Please check the device and its network connection.
      </div>
    </div>"""

    html  = _html_wrap(header_html, content_html)
    plain = (
        f"Aquarium Control System — ESP32 Offline\n"
        f"Timestamp: {now_str}\n\n"
        f"The ESP32 has been offline for 3 consecutive health pings (~30 s).\n"
        f"Please check the device and its network connection."
    )

    subject = f"{get_smtp_config()['smtp_subject']} – ESP32 Offline"
    _send(subject, plain, html)


# ── send_online_email ──────────────────────────────────────────────────────

def send_online_email() -> None:
    """Sends a styled confirmation email when the ESP32 comes back online."""
    if not is_offline_alerts_enabled():
        log.info("ESP32 Back Online alert email skipped (disabled by email mode: %s).", get_email_mode())
        return

    now_str = _now_str()

    header_html = f"""
    <div class="header">
      <h1>Aquarium Control System</h1>
      <p>Connectivity Update &nbsp;·&nbsp; {now_str}</p>
      <span class="badge badge-ok">ESP32 Back Online</span>
    </div>"""

    content_html = f"""
    <div class="section">
      <div class="section-title">Recovery Details</div>
      <div class="grid">
        <div class="row">
          <div class="cell-label">Event</div>
          <div class="cell-value" style="color:#4ade80;font-weight:700;">ESP32 Back Online</div>
        </div>
        <div class="row">
          <div class="cell-label">Restored at</div>
          <div class="cell-value">{now_str}</div>
        </div>
      </div>
    </div>
    <div class="section" style="text-align:center;padding:32px;">
      <div style="font-size:15px;color:#94a3b8;line-height:1.7;">
        The Aquarium Control System (ESP32) is back online<br>and responding to health pings normally.
      </div>
    </div>"""

    html  = _html_wrap(header_html, content_html)
    plain = (
        f"Aquarium Control System — ESP32 Back Online\n"
        f"Timestamp: {now_str}\n\n"
        f"The ESP32 is back online and responding to health pings."
    )

    subject = f"{get_smtp_config()['smtp_subject']} – ESP32 Back Online"
    _send(subject, plain, html)


# ── send_test_email ────────────────────────────────────────────────────────

def send_test_email() -> tuple[bool, str]:
    """Send an immediate test email to verify SMTP credentials and delivery."""
    smtp = get_smtp_config()
    sender = smtp["smtp_sender"]
    password = smtp["smtp_password"]
    recipient = smtp["smtp_recipient"]

    if not sender or not password:
        return False, "Missing SMTP credentials: Enter Sender Email and App Password in the settings below and click Save."
    if not recipient:
        return False, "Missing recipient: Enter Recipient Email in the settings below and click Save."

    now_str = _now_str()
    mode = get_email_mode()
    prefs = get_email_preferences()

    mode_label = {
        "all": "All Emails (Status Checks + Alerts)",
        "alerts_only": "Alerts Only (Errors & Offline Alerts)",
        "off": "Completely Off",
        "custom": "Custom Selection",
    }.get(mode, mode.title())

    header_html = f"""
    <div class="header">
      <h1>Aquarium Control System</h1>
      <p>SMTP Test Notification &nbsp;·&nbsp; {now_str}</p>
      <span class="badge badge-ok">Test Notification</span>
    </div>"""

    content_html = f"""
    <div class="section">
      <div class="section-title">Configuration Test Details</div>
      <div class="grid">
        <div class="row">
          <div class="cell-label">Status</div>
          <div class="cell-value" style="color:#4ade80;font-weight:700;">SMTP Delivery Successful</div>
        </div>
        <div class="row">
          <div class="cell-label">Timestamp</div>
          <div class="cell-value">{now_str}</div>
        </div>
        <div class="row">
          <div class="cell-label">Active Notification Mode</div>
          <div class="cell-value">{mode_label}</div>
        </div>
        <div class="row">
          <div class="cell-label">Status Checks (every {get_status_check_interval()}m)</div>
          <div class="cell-value">{'Enabled' if prefs['status_checks'] else 'Disabled'}</div>
        </div>
        <div class="row">
          <div class="cell-label">Critical Error Alerts</div>
          <div class="cell-value">{'Enabled' if prefs['errors'] else 'Disabled'}</div>
        </div>
        <div class="row">
          <div class="cell-label">Connectivity Alerts</div>
          <div class="cell-value">{'Enabled' if prefs['offline'] else 'Disabled'}</div>
        </div>
      </div>
    </div>
    <div class="section" style="text-align:center;padding:28px;">
      <div style="font-size:14px;color:#94a3b8;line-height:1.7;">
        This test confirms that your Raspberry Pi Collector can successfully reach the SMTP server<br>
        and deliver notifications to <strong>{recipient}</strong>.
      </div>
    </div>"""

    html = _html_wrap(header_html, content_html, footer_note="SMTP Configuration Test")
    plain = (
        f"Aquarium Control System — SMTP Test Notification\n"
        f"Timestamp: {now_str}\n\n"
        f"SMTP delivery test was successful!\n"
        f"Active Mode: {mode_label}\n"
        f"Recipient: {recipient}\n"
    )

    subject = f"{smtp['smtp_subject']} – SMTP Test"
    try:
        _send_now(subject, plain, html, bypass_enabled_check=True)
        return True, f"Test email sent successfully to {recipient}"
    except smtplib.SMTPAuthenticationError:
        return False, "SMTP Authentication Failed: Username and password not accepted. For Gmail, make sure you are using a 16-character App Password."
    except smtplib.SMTPConnectError as exc:
        return False, f"Could not connect to SMTP server ({smtp['smtp_host']}:{smtp['smtp_port']}): {exc}"
    except (socket.timeout, TimeoutError):
        return False, f"Connection timed out reaching SMTP server ({smtp['smtp_host']}:{smtp['smtp_port']}). Check internet or firewall."
    except ValueError as exc:
        return False, str(exc)
    except Exception as exc:
        log.error("Failed to send test email: %s", exc)
        return False, f"SMTP Error: {str(exc)}"

