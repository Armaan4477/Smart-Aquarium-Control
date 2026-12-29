"""
api.py — Flask REST API for querying stored aquarium data
Runs on port 5050 (configurable in config.py).
"""
import base64
import datetime
import hashlib
import io
import json
import logging
import re

from flask import Flask, jsonify, request, abort, Response
import db
import collector
import mailer
import config
import requests

log = logging.getLogger(__name__)
app = Flask(__name__, static_folder="static", static_url_path="/static")


# ── Docker-local Auth & IP Allowlist Middleware (SQLite-backed) ─────────────

def _get_client_ip() -> str:
    fwd = request.headers.get("X-Forwarded-For", "").split(",")[0].strip()
    ip = fwd or (request.remote_addr or "")
    if ip.startswith("::ffff:"):
        ip = ip[7:]
    return ip


def _hash_password(pw: str) -> str:
    return hashlib.sha256(pw.encode("utf-8")).hexdigest()


@app.before_request
def check_docker_auth():
    if request.path.startswith("/static/") or request.path in ("/health", "/favicon.ico"):
        return None
    if db.get_state("docker_auth_enabled", "false") != "true":
        return None

    client_ip = _get_client_ip()
    allowlist = db.get_ip_allowlist()
    if any(entry["ip"] == client_ip for entry in allowlist):
        return None

    auth_hdr = request.headers.get("Authorization", "")
    if auth_hdr.startswith("Basic "):
        try:
            decoded = base64.b64decode(auth_hdr[6:]).decode("utf-8", errors="ignore")
            user, pw = decoded.split(":", 1)
            stored_user = db.get_state("docker_auth_username", "Admin")
            stored_hash = db.get_state("docker_auth_password_hash", _hash_password("Admin"))
            if user == stored_user and _hash_password(pw) == stored_hash:
                return None
        except Exception:
            pass

    return Response(
        "Unauthorized",
        401,
        {"WWW-Authenticate": 'Basic realm="Smart Aquarium Control"'},
    )


# ── Multi-page HTML routes (matching ESP32 WebUI structure) ────────────────

@app.route("/")
def index():
    return app.send_static_file("index.html")


@app.route("/devicesettings")
def page_devicesettings():
    return app.send_static_file("devicesettings.html")


@app.route("/mainSchedules")
def page_main_schedules():
    return app.send_static_file("main_schedules.html")


@app.route("/tempschedules")
def page_temp_schedules():
    return app.send_static_file("tempschedules.html")


@app.route("/tempcontrol")
def page_temp_control():
    return app.send_static_file("tempcontrol.html")


@app.route("/displayctrl")
def page_display_ctrl():
    return app.send_static_file("displayctrl.html")


@app.route("/feedingctrl")
def page_feeding_ctrl():
    return app.send_static_file("feedingctrl.html")


@app.route("/emailConfig")
def page_email_config():
    return app.send_static_file("email_config.html")


@app.route("/dockerConfig")
def page_docker_config():
    return app.send_static_file("docker_config.html")


@app.route("/backuprestore")
def page_backup_restore():
    return app.send_static_file("backup_restore.html")


@app.route("/ota")
def page_ota():
    return app.send_static_file("ota.html")


@app.route("/auto_reboot")
def page_auto_reboot():
    return app.send_static_file("auto_reboot.html")


@app.route("/authconfig")
def page_auth_config():
    return app.send_static_file("auth_config.html")


@app.route("/wifiConfig")
def page_wifi_config():
    return app.send_static_file("wifi_config.html")


@app.route("/ntp_settings")
def page_ntp_settings():
    return app.send_static_file("ntp_settings.html")


@app.route("/api/config")
def get_config():
    """Return frontend-needed configuration."""
    conn = db.get_esp32_connection_config()
    return jsonify({
        "esp32_ip": conn["ip"],
        "esp32_port": conn["port"],
        "esp32_configured": conn["configured"],
    })


@app.get("/api/esp32_connection")
def get_esp32_connection():
    """Return DB-backed ESP32 connection settings (never exposes password)."""
    conn = db.get_esp32_connection_config()
    return jsonify({
        "ip": conn["ip"],
        "port": conn["port"],
        "username": conn["username"],
        "has_password": conn["has_password"],
        "configured": conn["configured"],
        "source": conn["source"],
    })


@app.post("/api/esp32_connection")
def save_esp32_connection():
    """Save ESP32 IP, port, username, and password to SQLite DB."""
    data = request.get_json(silent=True) or {}
    ip = data.get("ip", "")
    port = data.get("port", 82)
    username = data.get("username", "")
    password = data.get("password")
    try:
        updated = db.set_esp32_connection_config(ip=ip, username=username, password=password, port=port)
    except ValueError as e:
        return jsonify({"error": str(e)}), 400

    collector.reset_connection_caches()
    collector._health_ping()
    collector._poll_live_state()
    snap = collector.get_live_status_snapshot()
    return jsonify({
        "status": "ok",
        "ip": updated["ip"],
        "port": updated["port"],
        "username": updated["username"],
        "has_password": updated["has_password"],
        "configured": updated["configured"],
        "reachable": bool(snap.get("esp32_reachable", False)),
    })


# ── Docker-local Auth & IP Allowlist API (never hits ESP32) ────────────────

@app.get("/api/authConfig")
def get_docker_auth_config():
    return jsonify({
        "enabled": db.get_state("docker_auth_enabled", "false") == "true",
        "username": db.get_state("docker_auth_username", "Admin"),
        "clientIp": _get_client_ip(),
    })


@app.post("/api/authConfig")
def save_docker_auth_config():
    data = request.json or {}
    enabled = bool(data.get("enabled", False))
    username = str(data.get("username", "")).strip()
    password = str(data.get("password", ""))
    if enabled and (not username or len(username) >= 32):
        return jsonify({"error": "Invalid username"}), 400
    db.set_state("docker_auth_enabled", "true" if enabled else "false")
    if username:
        db.set_state("docker_auth_username", username)
    if password:
        if len(password) >= 32:
            return jsonify({"error": "Password too long"}), 400
        db.set_state("docker_auth_password_hash", _hash_password(password))
    elif db.get_state("docker_auth_password_hash") is None:
        db.set_state("docker_auth_password_hash", _hash_password("Admin"))
    return jsonify({"status": "success"})


@app.get("/api/ipAllowlist")
def get_docker_ip_allowlist():
    return jsonify(db.get_ip_allowlist())


@app.post("/api/ipAllowlist")
def save_docker_ip_allowlist():
    data = request.json
    if not isinstance(data, list):
        return jsonify({"error": "Expected JSON array"}), 400
    db.set_ip_allowlist(data)
    return jsonify({"success": True})


# ── Dedicated ESP32 Port 82 Forwarding (On-Demand Only) ────────────────────

def _esp32_forward(esp32_path: str, method: str = None, timeout: int = None):
    conn = db.get_esp32_connection_config()
    if not conn["configured"]:
        return jsonify({"error": "ESP32 connection not configured", "needs_setup": True}), 503

    method = method or request.method
    timeout = timeout or config.REQUEST_TIMEOUT
    url = f"http://{conn['ip']}:{conn['port']}{esp32_path}"
    auth = (conn["username"], conn["password"])
    try:
        if method == "GET":
            resp = requests.get(url, params=request.args, auth=auth, timeout=timeout)
        elif method == "POST":
            if request.files and "update" in request.files:
                f = request.files["update"]
                resp = requests.post(
                    url,
                    files={"update": (f.filename or "firmware.bin", f.stream, f.mimetype or "application/octet-stream")},
                    auth=auth,
                    timeout=120,
                )
            elif request.is_json:
                resp = requests.post(url, json=request.get_json(silent=True), auth=auth, timeout=timeout)
            elif request.form:
                resp = requests.post(url, data=request.form, auth=auth, timeout=timeout)
            else:
                resp = requests.post(url, data=request.get_data(), headers={"Content-Type": request.content_type or "application/json"}, auth=auth, timeout=timeout)
        elif method == "DELETE":
            resp = requests.delete(url, params=request.args, auth=auth, timeout=timeout)
        else:
            return jsonify({"error": "Method not allowed"}), 405

        resp.encoding = "utf-8"
        if "application/json" in resp.headers.get("Content-Type", ""):
            try:
                return jsonify(resp.json()), resp.status_code
            except ValueError:
                pass
        return Response(resp.content, status=resp.status_code, content_type=resp.headers.get("Content-Type", "text/plain"))
    except requests.exceptions.RequestException as e:
        log.error("ESP32 Port 82 error (%s %s): %s", method, esp32_path, e)
        return jsonify({"error": "ESP32 unreachable or timed out"}), 502


def _resp_status_code(res) -> int:
    if isinstance(res, tuple) and len(res) >= 2:
        return int(res[1])
    return getattr(res, "status_code", 200)


def _refresh_live_cache_async() -> None:
    try:
        collector._poll_live_state()
    except Exception as e:
        log.warning("Post-action live cache refresh failed: %s", e)


@app.get("/api/live_status")
def get_cached_live_status():
    """Return latest ESP32 live status cached in memory by collector.py (zero ESP32 hit)."""
    snap = collector.get_live_status_snapshot()
    if not snap.get("cached_at") and not collector.is_maintenance_mode():
        collector._poll_live_state()
        snap = collector.get_live_status_snapshot()
    return jsonify(snap)


@app.get("/api/temp_schedules/cached")
def get_cached_temp_schedules():
    """Return latest temporary schedules cached by collector.py (zero ESP32 hit)."""
    return jsonify(collector.get_temp_schedules_snapshot())


@app.get("/api/esp32/status")
def esp32_status():
    res = _esp32_forward("/api/status", "GET")
    if _resp_status_code(res) == 200:
        resp_obj = res[0] if isinstance(res, tuple) else res
        payload = resp_obj.get_json(silent=True)
        if isinstance(payload, dict):
            collector.update_live_state_cache(payload)
    return res


@app.post("/api/esp32/webui")
def esp32_webui_override():
    res = _esp32_forward("/api/webui/override", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.route("/api/esp32/relay/<int:num>", methods=["GET", "POST"])
def esp32_relay(num):
    res = _esp32_forward(f"/relay/{num}")
    if request.method == "POST" and _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/relay/oneclick")
def esp32_oneclick():
    res = _esp32_forward("/relay/oneclick", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/feeding_mode")
def esp32_feeding_mode():
    res = _esp32_forward("/api/feeding_mode", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/error/clear")
def esp32_error_clear():
    resp, code = None, 502
    res = _esp32_forward("/api/errors/clear", "POST")
    if isinstance(res, tuple):
        resp, code = res
    else:
        resp, code = res, 200
    if code == 200:
        try:
            collector._poll_live_state()
            collector._poll_status()
        except Exception as e:
            log.warning("Post-clear status refresh failed: %s", e)
    return resp, code


@app.get("/api/errors/status")
def get_cached_error_status():
    """Return latest error & acknowledgement bitmasks cached locally by collector.py (zero ESP32 hit)."""
    return jsonify({
        "active_errors": collector.latest_error_state.get("active_errors", 0),
        "acknowledged_errors": collector.latest_error_state.get("acknowledged_errors", 0),
        "is_offline": collector.uptime_state.get("is_offline", False),
    })


@app.get("/api/esp32/schedules")
def esp32_schedules():
    return _esp32_forward("/schedules", "GET")


@app.post("/api/esp32/schedule/add")
def esp32_schedule_add():
    res = _esp32_forward("/schedule/add", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/schedule/edit")
def esp32_schedule_edit():
    res = _esp32_forward("/schedule/edit", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/schedule/update")
def esp32_schedule_update():
    res = _esp32_forward("/schedule/update", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.delete("/api/esp32/schedule/delete")
def esp32_schedule_delete():
    res = _esp32_forward("/schedule/delete", "DELETE")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.get("/api/esp32/temp-schedules")
def esp32_temp_schedules():
    res = _esp32_forward("/temp-schedules", "GET")
    if _resp_status_code(res) == 200:
        resp_obj = res[0] if isinstance(res, tuple) else res
        payload = resp_obj.get_json(silent=True)
        if isinstance(payload, list):
            collector.update_temp_schedules_cache(payload)
    return res


@app.post("/api/esp32/temp-schedule/add")
def esp32_temp_schedule_add():
    res = _esp32_forward("/temp-schedule/add", "POST")
    if _resp_status_code(res) == 200:
        collector.refresh_temp_schedules_cache()
        _refresh_live_cache_async()
    return res


@app.delete("/api/esp32/temp-schedule/delete")
def esp32_temp_schedule_delete():
    res = _esp32_forward("/temp-schedule/delete", "DELETE")
    if _resp_status_code(res) == 200:
        collector.refresh_temp_schedules_cache()
        _refresh_live_cache_async()
    return res


@app.get("/api/esp32/display/schedule")
def esp32_display_get():
    return _esp32_forward("/display/schedule", "GET")


@app.post("/api/esp32/display/schedule/save")
def esp32_display_save():
    res = _esp32_forward("/display/schedule/save", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.get("/api/esp32/wavemaker")
def esp32_wavemaker_get():
    return _esp32_forward("/api/wavemaker", "GET")


@app.post("/api/esp32/wavemaker/save")
def esp32_wavemaker_save():
    res = _esp32_forward("/api/wavemaker", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.get("/api/esp32/feeding/config")
def esp32_feeding_get():
    return _esp32_forward("/api/feeding/config", "GET")


@app.post("/api/esp32/feeding/config")
def esp32_feeding_save():
    res = _esp32_forward("/api/feeding/config", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.get("/api/esp32/calibration/settings")
def esp32_cal_get():
    return _esp32_forward("/calibration/settings", "GET")


@app.post("/api/esp32/calibration/save")
def esp32_cal_save():
    res = _esp32_forward("/calibration/save", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.get("/api/esp32/temperature/raw")
def esp32_temp_raw():
    return _esp32_forward("/temperature/raw", "GET")


@app.get("/api/esp32/time")
def esp32_time():
    return _esp32_forward("/time", "GET")


@app.post("/api/esp32/sync_time")
def esp32_sync_time():
    res = _esp32_forward("/api/sync_time", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/sync_ntp")
def esp32_sync_ntp():
    res = _esp32_forward("/api/sync_ntp", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.route("/api/esp32/ntpConfig", methods=["GET", "POST"])
def esp32_ntp_config():
    return _esp32_forward("/api/ntpConfig")


@app.post("/api/esp32/testNtp")
def esp32_test_ntp():
    return _esp32_forward("/api/testNtp", "POST")


@app.route("/api/esp32/auto_reboot", methods=["GET", "POST"])
def esp32_auto_reboot():
    return _esp32_forward("/api/auto_reboot")


@app.route("/api/esp32/emailConfig", methods=["GET", "POST"])
def esp32_email_config():
    return _esp32_forward("/api/emailConfig")


@app.route("/api/esp32/dockerConfig", methods=["GET", "POST"])
def esp32_docker_config():
    return _esp32_forward("/api/dockerConfig")


@app.route("/api/esp32/themeConfig", methods=["GET", "POST"])
def esp32_theme_config():
    return _esp32_forward("/api/themeConfig")


@app.get("/api/esp32/wifi/scan")
def esp32_wifi_scan():
    return _esp32_forward("/api/wifi/scan", "GET", timeout=20)


@app.route("/api/esp32/wifi/config", methods=["GET", "POST"])
def esp32_wifi_config():
    return _esp32_forward("/api/wifi/config")


@app.get("/api/esp32/wifi/status")
def esp32_wifi_status():
    return _esp32_forward("/api/wifi/status", "GET")


_DOCKER_BACKUP_KEYS = ("backupType", "dockerAuthConfig", "dockerAllowedIPs", "dockerEmailConfig", "dockerEsp32Connection")
_DOCKER_SECTION_KEYS = ("dockerAuthConfig", "dockerAllowedIPs", "dockerEmailConfig", "dockerEsp32Connection")
_DOCKER_RESET_CHECK_KEYS = ("dockerAuthConfig", "dockerAllowedIPs", "dockerEmailConfig")


def _export_docker_backup_fields() -> dict:
    """Collect Docker-side persistent settings stored in SQLite for complete backups."""
    prefs = mailer.get_email_preferences()
    smtp = mailer.get_smtp_config()
    esp_conn = db.get_esp32_connection_config()
    return {
        "backupType": "complete",
        "dockerAuthConfig": {
            "enabled": db.get_state("docker_auth_enabled", "false") == "true",
            "username": db.get_state("docker_auth_username", "Admin"),
            "passwordHash": db.get_state("docker_auth_password_hash", _hash_password("Admin")),
        },
        "dockerAllowedIPs": db.get_ip_allowlist(),
        "dockerEmailConfig": {
            "email_mode": mailer.get_email_mode(),
            "include_status_check": prefs["status_checks"],
            "include_errors": prefs["errors"],
            "include_offline": prefs["offline"],
            "email_interval_minutes": mailer.get_status_check_interval(),
            "smtp_host": smtp["smtp_host"],
            "smtp_port": smtp["smtp_port"],
            "smtp_sender": smtp["smtp_sender"],
            "smtp_password": smtp["smtp_password"],
            "smtp_recipient": smtp["smtp_recipient"],
            "smtp_subject": smtp["smtp_subject"],
        },
        "dockerEsp32Connection": {
            "ip": esp_conn["ip"],
            "port": esp_conn["port"],
            "username": esp_conn["username"],
            "password": esp_conn["password"],
        },
    }


def _restore_docker_backup_fields(payload: dict) -> None:
    """Apply Docker-side SQLite sections, resetting omitted sections to blank/defaults."""
    # 1. Docker Auth Config (default: disabled, Admin/Admin)
    if "dockerAuthConfig" in payload and isinstance(payload["dockerAuthConfig"], dict):
        cfg = payload["dockerAuthConfig"]
        db.set_state("docker_auth_enabled", "true" if cfg.get("enabled") else "false")
        uname = str(cfg.get("username", "")).strip()
        db.set_state("docker_auth_username", uname if (uname and len(uname) < 32) else "Admin")
        if cfg.get("passwordHash"):
            db.set_state("docker_auth_password_hash", str(cfg["passwordHash"]))
        elif cfg.get("password"):
            db.set_state("docker_auth_password_hash", _hash_password(str(cfg["password"])))
        else:
            db.set_state("docker_auth_password_hash", _hash_password("Admin"))
    else:
        db.set_state("docker_auth_enabled", "false")
        db.set_state("docker_auth_username", "Admin")
        db.set_state("docker_auth_password_hash", _hash_password("Admin"))

    # 2. Docker IP Allowlist (default: empty)
    if "dockerAllowedIPs" in payload and isinstance(payload["dockerAllowedIPs"], list):
        db.set_ip_allowlist(payload["dockerAllowedIPs"])
    else:
        db.set_ip_allowlist([])

    # 3. Docker Collector Email & SMTP Settings (default: off, blank credentials)
    if "dockerEmailConfig" in payload and isinstance(payload["dockerEmailConfig"], dict):
        ecfg = payload["dockerEmailConfig"]
        if any(k in ecfg for k in ("include_status_check", "include_errors", "include_offline")):
            mailer.set_email_preferences(
                status_checks=ecfg.get("include_status_check"),
                errors=ecfg.get("include_errors"),
                offline=ecfg.get("include_offline"),
            )
        else:
            mailer.set_email_mode(ecfg.get("email_mode", getattr(config, "DEFAULT_EMAIL_MODE", "off")))
        mailer.set_status_check_interval(
            ecfg.get("email_interval_minutes", getattr(config, "DEFAULT_EMAIL_INTERVAL_MINUTES", 90))
        )
        mailer.set_smtp_config(
            smtp_host=ecfg.get("smtp_host", getattr(config, "DEFAULT_SMTP_HOST", "smtp.gmail.com")),
            smtp_port=ecfg.get("smtp_port", getattr(config, "DEFAULT_SMTP_PORT", 465)),
            smtp_sender=ecfg.get("smtp_sender", ""),
            smtp_recipient=ecfg.get("smtp_recipient", ""),
            smtp_subject=ecfg.get("smtp_subject", getattr(config, "DEFAULT_SMTP_SUBJECT", "Aquarium Control Logs")),
        )
        db.set_state("smtp_password", str(ecfg.get("smtp_password") or "").strip())
    else:
        mailer.set_email_mode(getattr(config, "DEFAULT_EMAIL_MODE", "off"))
        mailer.set_status_check_interval(getattr(config, "DEFAULT_EMAIL_INTERVAL_MINUTES", 90))
        mailer.set_smtp_config(
            smtp_host=getattr(config, "DEFAULT_SMTP_HOST", "smtp.gmail.com"),
            smtp_port=getattr(config, "DEFAULT_SMTP_PORT", 465),
            smtp_sender="",
            smtp_recipient="",
            smtp_subject=getattr(config, "DEFAULT_SMTP_SUBJECT", "Aquarium Control Logs"),
        )
        db.set_state("smtp_password", "")

    # 4. Docker ESP32 Connection Settings (preserve current link when omitted)
    if "dockerEsp32Connection" in payload and isinstance(payload["dockerEsp32Connection"], dict):
        ccfg = payload["dockerEsp32Connection"]
        cip = str(ccfg.get("ip", "")).strip()
        cuser = str(ccfg.get("username", "")).strip()
        cpass = ccfg.get("password")
        cport = ccfg.get("port", 82)
        if cip and cuser and cpass:
            try:
                db.set_esp32_connection_config(ip=cip, username=cuser, password=str(cpass), port=cport)
                collector.reset_connection_caches()
            except ValueError as e:
                log.warning("Skipping invalid dockerEsp32Connection in backup: %s", e)


@app.get("/api/esp32/backup")
def esp32_backup():
    conn = db.get_esp32_connection_config()
    if not conn["configured"]:
        return jsonify({"error": "ESP32 connection not configured", "needs_setup": True}), 503
    url = f"http://{conn['ip']}:{conn['port']}/api/backup"
    try:
        resp = requests.get(url, auth=(conn["username"], conn["password"]), timeout=config.REQUEST_TIMEOUT)
        resp.encoding = "utf-8"
        if resp.status_code != 200:
            return Response(resp.content, status=resp.status_code, content_type=resp.headers.get("Content-Type", "application/json"))
        data = resp.json()
        data.update(_export_docker_backup_fields())
        return jsonify(data)
    except (requests.exceptions.RequestException, ValueError) as e:
        log.error("ESP32 backup failed: %s", e)
        return jsonify({"error": "ESP32 unreachable or returned invalid backup JSON"}), 502


@app.post("/api/esp32/restore/check")
def esp32_restore_check():
    conn = db.get_esp32_connection_config()
    if not conn["configured"]:
        return jsonify({"error": "ESP32 connection not configured", "needs_setup": True}), 503
    payload = request.get_json(silent=True)
    if not isinstance(payload, dict):
        return jsonify({"error": "Failed to parse JSON"}), 400
    esp_payload = {k: v for k, v in payload.items() if k not in _DOCKER_BACKUP_KEYS}
    url = f"http://{conn['ip']}:{conn['port']}/api/restore/check"
    try:
        resp = requests.post(url, json=esp_payload, auth=(conn["username"], conn["password"]), timeout=config.REQUEST_TIMEOUT)
        resp.encoding = "utf-8"
        if resp.status_code != 200:
            return Response(resp.content, status=resp.status_code, content_type=resp.headers.get("Content-Type", "application/json"))
        result = resp.json()
        docker_reset_fields = [dk for dk in _DOCKER_RESET_CHECK_KEYS if dk not in payload]
        result["isCompleteBackup"] = any(dk in payload for dk in _DOCKER_SECTION_KEYS)
        result["dockerResetFields"] = docker_reset_fields
        return jsonify(result)
    except (requests.exceptions.RequestException, ValueError) as e:
        log.error("ESP32 restore check failed: %s", e)
        return jsonify({"error": "ESP32 unreachable or timed out"}), 502


@app.post("/api/esp32/restore")
def esp32_restore():
    conn = db.get_esp32_connection_config()
    if not conn["configured"]:
        return jsonify({"error": "ESP32 connection not configured", "needs_setup": True}), 503
    payload = request.get_json(silent=True)
    if not isinstance(payload, dict):
        return jsonify({"error": "Failed to parse JSON"}), 400
    esp_payload = {k: v for k, v in payload.items() if k not in _DOCKER_BACKUP_KEYS}
    url = f"http://{conn['ip']}:{conn['port']}/api/restore"
    try:
        resp = requests.post(url, json=esp_payload, auth=(conn["username"], conn["password"]), timeout=config.REQUEST_TIMEOUT)
        resp.encoding = "utf-8"
        if resp.status_code != 200:
            return Response(resp.content, status=resp.status_code, content_type=resp.headers.get("Content-Type", "application/json"))
        _restore_docker_backup_fields(payload)
        try:
            return jsonify(resp.json()), resp.status_code
        except ValueError:
            return jsonify({"status": "success"}), 200
    except requests.exceptions.RequestException as e:
        log.error("ESP32 restore failed: %s", e)
        return jsonify({"error": "ESP32 unreachable or timed out"}), 502


@app.get("/api/esp32/ota_status")
def esp32_ota_status():
    return _esp32_forward("/api/ota_status", "GET")


@app.post("/api/esp32/ota_cancel")
def esp32_ota_cancel():
    res = _esp32_forward("/api/ota_cancel", "POST")
    if _resp_status_code(res) == 200:
        _refresh_live_cache_async()
    return res


@app.post("/api/esp32/rollback")
def esp32_rollback():
    return _esp32_forward("/api/rollback", "POST")


@app.post("/api/esp32/reboot")
def esp32_reboot():
    return _esp32_forward("/api/reboot", "POST")


@app.post("/api/esp32/reset")
def esp32_reset():
    return _esp32_forward("/api/reset", "POST")


_ota_progress = {"active": False, "stage": "idle", "percent": 0, "sent": 0, "total": 0}


@app.get("/api/esp32/ota_progress")
def esp32_ota_progress():
    return jsonify(_ota_progress)


class _ProgressBytesIO(io.BytesIO):
    """BytesIO with __len__ so requests sends Content-Length (not chunked) while streaming progress."""
    def __init__(self, buf: bytes, on_progress):
        super().__init__(buf)
        self._total = len(buf)
        self._on_progress = on_progress

    def __len__(self):
        return self._total

    def read(self, size: int = -1) -> bytes:
        chunk = super().read(size)
        if chunk:
            self._on_progress(self.tell(), self._total)
        return chunk


def _stream_firmware_to_esp32(data: bytes, filename: str, params) -> Response:
    """Package raw firmware bytes as multipart/form-data and stream them to ESP32 port 82."""
    boundary = "----AquariumOtaBoundary7f3a9c"
    header = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="update"; filename="{filename}"\r\n'
        f"Content-Type: application/octet-stream\r\n\r\n"
    ).encode("utf-8")
    footer = f"\r\n--{boundary}--\r\n".encode("utf-8")
    payload = header + data + footer
    total_len = len(payload)

    _ota_progress["active"] = True
    _ota_progress["stage"] = "uploading"
    _ota_progress["percent"] = 0
    _ota_progress["sent"] = 0
    _ota_progress["total"] = total_len

    def on_prog(sent: int, total: int):
        _ota_progress["sent"] = sent
        _ota_progress["percent"] = min(99, int((sent * 100) / total)) if total else 0

    conn = db.get_esp32_connection_config()
    if not conn["configured"]:
        _ota_progress["active"] = False
        _ota_progress["stage"] = "idle"
        return jsonify({"error": "ESP32 connection not configured", "needs_setup": True}), 503

    stream = _ProgressBytesIO(payload, on_prog)
    url = f"http://{conn['ip']}:{conn['port']}/update"
    try:
        resp = requests.post(
            url,
            params=params,
            data=stream,
            headers={"Content-Type": f"multipart/form-data; boundary={boundary}"},
            auth=(conn["username"], conn["password"]),
            timeout=120,
        )
        _ota_progress["sent"] = total_len
        _ota_progress["percent"] = 100
        return Response(resp.content, status=resp.status_code, content_type=resp.headers.get("Content-Type", "text/plain"))
    except requests.exceptions.RequestException as e:
        log.error("ESP32 OTA error: %s", e)
        return jsonify({"error": f"ESP32 OTA failed: {e}"}), 502
    finally:
        _ota_progress["active"] = False
        _ota_progress["stage"] = "idle"


def _ghcr_auth_headers(repo: str) -> dict:
    """Obtain an anonymous pull bearer token for a public GHCR repository."""
    tok_resp = requests.get(
        f"https://ghcr.io/token?scope=repository:{repo}:pull",
        timeout=config.REQUEST_TIMEOUT,
    )
    tok_resp.raise_for_status()
    token = tok_resp.json().get("token")
    if not token:
        raise RuntimeError("GHCR did not return a pull token")
    return {"Authorization": f"Bearer {token}"}


def _ghcr_download_blob(repo: str, digest: str, headers: dict, max_bytes: int = 4 * 1024 * 1024) -> bytes:
    """Download an OCI blob from GHCR and verify its sha256 digest."""
    if not digest or not digest.startswith("sha256:"):
        raise ValueError(f"Unsupported OCI digest: {digest}")
    expected_hex = digest.split(":", 1)[1].lower()
    resp = requests.get(
        f"https://ghcr.io/v2/{repo}/blobs/{digest}",
        headers=headers,
        timeout=60,
        stream=True,
    )
    resp.raise_for_status()
    buf = io.BytesIO()
    for chunk in resp.iter_content(chunk_size=65536):
        if chunk:
            buf.write(chunk)
            if buf.tell() > max_bytes:
                raise ValueError("Firmware blob exceeds maximum allowed size")
    data = buf.getvalue()
    actual_hex = hashlib.sha256(data).hexdigest().lower()
    if actual_hex != expected_hex:
        raise ValueError(f"SHA-256 mismatch (expected {expected_hex}, got {actual_hex})")
    return data


def _ghcr_inspect_firmware() -> tuple[str, dict, dict, dict]:
    """Fetch OCI manifest and firmware.json metadata from GHCR on demand."""
    repo = config.FIRMWARE_GHCR_REPO.strip().lower()
    tag = config.FIRMWARE_GHCR_TAG.strip() or "latest"
    headers = _ghcr_auth_headers(repo)
    man_headers = {
        **headers,
        "Accept": "application/vnd.oci.image.manifest.v1+json, application/vnd.docker.distribution.manifest.v2+json",
    }
    man_resp = requests.get(
        f"https://ghcr.io/v2/{repo}/manifests/{tag}",
        headers=man_headers,
        timeout=config.REQUEST_TIMEOUT,
    )
    if man_resp.status_code in (401, 403):
        raise PermissionError("GHCR package is private or inaccessible (ensure aquarium-firmware is Public)")
    if man_resp.status_code == 404:
        raise FileNotFoundError(f"No firmware artifact found at ghcr.io/{repo}:{tag}")
    man_resp.raise_for_status()
    manifest = man_resp.json()

    layers = manifest.get("layers", [])
    meta_layer = None
    bin_layer = None
    for layer in layers:
        title = (layer.get("annotations") or {}).get("org.opencontainers.image.title", "")
        media = layer.get("mediaType", "")
        if title == "firmware.json" or media == "application/json":
            meta_layer = layer
        elif title.endswith(".bin") or media == "application/octet-stream":
            bin_layer = layer

    if not bin_layer:
        raise ValueError("OCI manifest does not contain a firmware .bin layer")

    meta = {}
    if meta_layer and meta_layer.get("digest"):
        raw_meta = _ghcr_download_blob(repo, meta_layer["digest"], headers, max_bytes=256 * 1024)
        meta = json.loads(raw_meta.decode("utf-8"))
    else:
        ann = manifest.get("annotations") or {}
        meta = {
            "version": ann.get("org.opencontainers.image.version", "unknown"),
            "date": "unknown",
            "sha256": (bin_layer.get("digest") or "").replace("sha256:", ""),
            "size": bin_layer.get("size", 0),
        }

    return repo, headers, meta, bin_layer


@app.post("/api/esp32/update")
def esp32_ota_update():
    if "update" not in request.files:
        return jsonify({"error": "No firmware file provided"}), 400
    f = request.files["update"]
    data = f.read()
    filename = f.filename or "firmware.bin"
    return _stream_firmware_to_esp32(data, filename, request.args)


@app.get("/api/esp32/ota/online_check")
def esp32_ota_online_check():
    """On-demand check of the latest firmware published on GHCR vs current ESP32 firmware."""
    try:
        repo, _, meta, bin_layer = _ghcr_inspect_firmware()
    except PermissionError as e:
        return jsonify({"error": str(e)}), 403
    except FileNotFoundError as e:
        return jsonify({"error": str(e)}), 404
    except (requests.exceptions.RequestException, ValueError, RuntimeError) as e:
        log.error("GHCR firmware check failed: %s", e)
        return jsonify({"error": f"Failed to check online firmware: {e}"}), 502

    current_version = None
    current_date = None
    conn = db.get_esp32_connection_config()
    if conn["configured"]:
        try:
            esp_resp = requests.get(
                f"http://{conn['ip']}:{conn['port']}/api/ota_status",
                auth=(conn["username"], conn["password"]),
                timeout=config.REQUEST_TIMEOUT,
            )
            if esp_resp.ok:
                esp_data = esp_resp.json()
                current_version = esp_data.get("version")
                current_date = esp_data.get("date")
        except requests.exceptions.RequestException:
            pass

    remote_ver = meta.get("version")
    up_to_date = bool(
        current_version
        and remote_ver
        and current_version.strip().lower() == remote_ver.strip().lower()
    )
    return jsonify({
        "repo": repo,
        "tag": config.FIRMWARE_GHCR_TAG,
        "version": remote_ver or "unknown",
        "date": meta.get("date") or "unknown",
        "size": meta.get("size") or bin_layer.get("size", 0),
        "sha256": meta.get("sha256") or (bin_layer.get("digest") or "").replace("sha256:", ""),
        "current_version": current_version,
        "current_date": current_date,
        "up_to_date": up_to_date,
    })


@app.post("/api/esp32/ota/online_update")
def esp32_ota_online_update():
    """Download the verified firmware .bin from GHCR on demand and flash it to the ESP32."""
    _ota_progress["active"] = True
    _ota_progress["stage"] = "downloading"
    _ota_progress["percent"] = 0
    _ota_progress["sent"] = 0
    _ota_progress["total"] = 0

    try:
        repo, headers, meta, bin_layer = _ghcr_inspect_firmware()
        digest = bin_layer.get("digest", "")
        bin_data = _ghcr_download_blob(repo, digest, headers, max_bytes=4 * 1024 * 1024)
        expected_meta_sha = (meta.get("sha256") or "").lower()
        actual_sha = hashlib.sha256(bin_data).hexdigest().lower()
        if expected_meta_sha and actual_sha != expected_meta_sha:
            raise ValueError("Downloaded binary SHA-256 does not match firmware.json")
        if len(bin_data) < 65536 or bin_data[0] != 0xE9:
            raise ValueError("Downloaded file is not a valid ESP32 firmware image")
    except PermissionError as e:
        _ota_progress["active"] = False
        _ota_progress["stage"] = "idle"
        return jsonify({"error": str(e)}), 403
    except FileNotFoundError as e:
        _ota_progress["active"] = False
        _ota_progress["stage"] = "idle"
        return jsonify({"error": str(e)}), 404
    except (requests.exceptions.RequestException, ValueError, RuntimeError) as e:
        _ota_progress["active"] = False
        _ota_progress["stage"] = "idle"
        log.error("GHCR firmware download failed: %s", e)
        return jsonify({"error": f"Failed to download online firmware: {e}"}), 502

    return _stream_firmware_to_esp32(bin_data, "automation.ino.bin", request.args)


@app.get("/api/esp32/logs")
def esp32_live_logs():
    return _esp32_forward("/api/logs", "GET")

@app.post("/api/force_refresh")
def force_refresh():
    """Manually force a fresh poll of status and logs from ESP32."""
    try:
        collector._poll_live_state()
        collector._poll_status()
        collector._poll_logs()
        return jsonify({"status": "ok"})
    except Exception as e:
        log.error(f"Force refresh failed: {e}")
        return jsonify({"error": str(e)}), 500

@app.get("/api/email_config")
def get_email_config():
    """Return email notification configuration."""
    mode = mailer.get_email_mode()
    prefs = mailer.get_email_preferences()
    smtp = mailer.get_smtp_config()
    return jsonify({
        "status": "ok",
        "email_enabled": mode != "off",
        "email_mode": mode,
        "include_status_check": prefs["status_checks"],
        "include_errors": prefs["errors"],
        "include_offline": prefs["offline"],
        "email_interval_minutes": mailer.get_status_check_interval(),
        "smtp_host": smtp["smtp_host"],
        "smtp_port": smtp["smtp_port"],
        "smtp_sender": smtp["smtp_sender"],
        "smtp_recipient": smtp["smtp_recipient"],
        "smtp_subject": smtp["smtp_subject"],
        "has_password": bool(smtp["smtp_password"]),
        "recipient": smtp["smtp_recipient"],
        "sender": smtp["smtp_sender"],
    })

@app.post("/api/email_config")
def set_email_config():
    """Update email notification and SMTP configuration."""
    data = request.json or {}

    # 1. Update SMTP configuration if provided
    if any(k in data for k in ("smtp_host", "smtp_port", "smtp_sender", "smtp_password", "smtp_recipient", "smtp_subject")):
        mailer.set_smtp_config(
            smtp_host=data.get("smtp_host"),
            smtp_port=data.get("smtp_port"),
            smtp_sender=data.get("smtp_sender"),
            smtp_password=data.get("smtp_password"),
            smtp_recipient=data.get("smtp_recipient"),
            smtp_subject=data.get("smtp_subject"),
        )

    # 2. Update status check frequency interval if provided
    if "email_interval_minutes" in data:
        mailer.set_status_check_interval(data["email_interval_minutes"])

    # 3. Determine the notification state from the request.
    #
    #    Priority order (most-specific wins):
    #      a) If per-category prefs are present, derive mode from them —
    #         this is the canonical path used by the redesigned frontend.
    #      b) Otherwise, if an explicit email_mode string is provided, use it.
    #      c) Otherwise, if only the legacy email_enabled boolean is present,
    #         map it to 'all' or 'off'.
    #
    #    This avoids the previous double-write bug where set_email_mode() ran
    #    first (overwriting prefs with mode defaults), then set_email_preferences()
    #    ran and overwrote them again — causing a race when both were sent together.

    has_prefs = any(k in data for k in ("include_status_check", "include_errors", "include_offline"))

    if has_prefs:
        # Let set_email_preferences() be the single writer; it derives and
        # stores the correct mode from the actual pref values.
        mailer.set_email_preferences(
            status_checks=data.get("include_status_check"),
            errors=data.get("include_errors"),
            offline=data.get("include_offline"),
        )
    elif "email_mode" in data:
        mailer.set_email_mode(data["email_mode"])
    elif "email_enabled" in data:
        mailer.set_email_mode("all" if data["email_enabled"] else "off")

    mode = mailer.get_email_mode()
    prefs = mailer.get_email_preferences()
    smtp = mailer.get_smtp_config()
    return jsonify({
        "status": "ok",
        "email_mode": mode,
        "email_enabled": mode != "off",
        "include_status_check": prefs["status_checks"],
        "include_errors": prefs["errors"],
        "include_offline": prefs["offline"],
        "email_interval_minutes": mailer.get_status_check_interval(),
        "smtp_host": smtp["smtp_host"],
        "smtp_port": smtp["smtp_port"],
        "smtp_sender": smtp["smtp_sender"],
        "smtp_recipient": smtp["smtp_recipient"],
        "smtp_subject": smtp["smtp_subject"],
        "has_password": bool(smtp["smtp_password"]),
        "recipient": smtp["smtp_recipient"],
        "sender": smtp["smtp_sender"],
    })

@app.post("/api/email_test")
def test_email():
    """Send a test email notification to verify SMTP delivery."""
    success, msg = mailer.send_test_email()
    return jsonify({
        "status": "ok" if success else "error",
        "success": success,
        "message": msg
    }), (200 if success else 400)


@app.get("/api/maintenance")
def get_maintenance():
    """Return maintenance mode status."""
    until = db.get_state("maintenance_mode_until")
    if until:
        try:
            until_dt = datetime.datetime.strptime(until, "%Y-%m-%dT%H:%M:%SZ")
            if datetime.datetime.utcnow() < until_dt:
                return jsonify({"active": True, "until": until})
        except ValueError:
            pass
    return jsonify({"active": False, "until": None})

@app.post("/api/maintenance")
def set_maintenance():
    """Update maintenance mode."""
    data = request.json
    if not data:
        return jsonify({"error": "Invalid request"}), 400
    
    action = data.get("action")
    if action == "stop":
        db.set_state("maintenance_mode_until", "")
        return jsonify({"active": False, "until": None})
    elif action == "start":
        hours = _parse_int(data.get("hours"), default=0, min_v=0, max_v=72)
        minutes = _parse_int(data.get("minutes"), default=0, min_v=0, max_v=59)
        
        if hours == 0 and minutes == 0:
            return jsonify({"error": "Duration must be greater than 0"}), 400
            
        duration = datetime.timedelta(hours=hours, minutes=minutes)
        until_dt = datetime.datetime.utcnow() + duration
        until_str = until_dt.strftime("%Y-%m-%dT%H:%M:%SZ")
        db.set_state("maintenance_mode_until", until_str)
        return jsonify({"active": True, "until": until_str})
        
    return jsonify({"error": "Invalid action"}), 400


# ── helpers ────────────────────────────────────────────────────────────────

def _row_to_dict(row) -> dict:
    return dict(row)


def _parse_int(val, default: int, min_v: int = 1, max_v: int = 1000) -> int:
    try:
        return max(min_v, min(max_v, int(val)))
    except (TypeError, ValueError):
        return default


# ── status & temperature ────────────────────────────────────────────────────

@app.get("/temperature")
def get_temperature():
    """
    Return historical temperature readings.
    Query params:
      limit=N        max rows (default 100, max 1000)
      since=ISO      only rows after this UTC datetime (e.g. 2026-05-01T00:00:00Z)
    """
    limit = _parse_int(request.args.get("limit"), default=100, max_v=100000)
    since = request.args.get("since")

    query = "SELECT * FROM status_readings"
    params: list = []

    if since:
        query += " WHERE collected_at > ?"
        params.append(since)

    query += " ORDER BY collected_at DESC LIMIT ?"
    params.append(limit)

    with db.get_conn() as conn:
        rows = conn.execute(query, params).fetchall()

    return jsonify([_row_to_dict(r) for r in rows])


@app.get("/temperature/latest")
def get_temperature_latest():
    """Return the single most recent status reading."""
    with db.get_conn() as conn:
        row = conn.execute(
            "SELECT * FROM status_readings ORDER BY collected_at DESC LIMIT 1"
        ).fetchone()
    if not row:
        return jsonify({"error": "No data yet"}), 404
    
    result = _row_to_dict(row)

    int_enabled = bool(result.get("internal_enabled", 1))
    ext_enabled = bool(result.get("external_enabled", 1))
    result["internal_enabled"] = int_enabled
    result["external_enabled"] = ext_enabled

    # If sensors are disabled or in an error state, do not return stale temperatures
    active_errs = result.get("active_errors") or 0
    if not int_enabled or (active_errs & (1 << 2)):
        result["internal_c"] = None
    if not ext_enabled or (active_errs & (1 << 3)):
        result["external_c"] = None

    result["is_offline"]     = collector.uptime_state.get("is_offline", False)
    result["uptime_pending"] = collector.uptime_state.get("uptime_pending", False)
    result["docker_disabled"] = collector.uptime_state.get("docker_disabled", False)
    return jsonify(result)


@app.get("/temperature/range")
def get_temperature_range():
    """
    Return min/max/avg temperatures over a time window.
    Query params:
      hours=N    look-back window in hours (default 24, max 720)
    """
    hours = _parse_int(request.args.get("hours"), default=24, min_v=1, max_v=720)
    since = (datetime.datetime.utcnow() - datetime.timedelta(hours=hours)).strftime(
        "%Y-%m-%dT%H:%M:%SZ"
    )
    with db.get_conn() as conn:
        row = conn.execute(
            """SELECT
                   COUNT(*)          AS count,
                   MIN(internal_c)   AS internal_min,
                   MAX(internal_c)   AS internal_max,
                   AVG(internal_c)   AS internal_avg,
                   MIN(external_c)   AS external_min,
                   MAX(external_c)   AS external_max,
                   AVG(external_c)   AS external_avg
               FROM status_readings
               WHERE collected_at > ?""",
            (since,),
        ).fetchone()
    result = _row_to_dict(row)
    result["window_hours"] = hours
    # round averages
    for key in ("internal_avg", "external_avg"):
        if result.get(key) is not None:
            result[key] = round(result[key], 2)
    return jsonify(result)


# ── relay & errors ─────────────────────────────────────────────────────────

@app.get("/relays")
def get_relays():
    """
    Return historical relay + override + error state snapshots.
    Query params:
      limit=N    (default 100)
      since=ISO
    """
    limit = _parse_int(request.args.get("limit"), default=100)
    since = request.args.get("since")

    query  = """SELECT collected_at, esp32_time,
                       relay1, relay2, relay3,
                       override1, override2,
                       active_errors, acknowledged_errors,
                       uptime_seconds, uptime_days, time_synced
                FROM status_readings"""
    params: list = []
    if since:
        query += " WHERE collected_at > ?"
        params.append(since)
    query += " ORDER BY collected_at DESC LIMIT ?"
    params.append(limit)

    with db.get_conn() as conn:
        rows = conn.execute(query, params).fetchall()
    return jsonify([_row_to_dict(r) for r in rows])


@app.get("/relays/latest")
def get_relays_latest():
    """Return the current relay / override / error / uptime snapshot."""
    with db.get_conn() as conn:
        row = conn.execute(
            """SELECT collected_at, esp32_time,
                      relay1, relay2, relay3,
                      override1, override2,
                      active_errors, acknowledged_errors,
                      uptime_seconds, uptime_days, time_synced
               FROM status_readings ORDER BY collected_at DESC LIMIT 1"""
        ).fetchone()
    if not row:
        return jsonify({"error": "No data yet"}), 404
    
    result = _row_to_dict(row)
    result["is_offline"]     = collector.uptime_state.get("is_offline", False)
    result["uptime_pending"] = collector.uptime_state.get("uptime_pending", False)
    return jsonify(result)


# ── logs ───────────────────────────────────────────────────────────────────

@app.route("/logs")
def page_logs():
    return app.send_static_file("logs.html")


@app.get("/api/logs")
def get_logs():
    """
    Return stored SQLite log entries.
    Query params:
      limit=N      (default 100, max 1000)
      since=ISO
      search=TEXT  case-insensitive substring filter on message
    """
    limit  = _parse_int(request.args.get("limit"), default=100)
    since  = request.args.get("since")
    search = request.args.get("search", "").strip()

    clauses: list[str] = []
    params:  list      = []

    if since:
        clauses.append("collected_at > ?")
        params.append(since)
    if search:
        clauses.append("LOWER(message) LIKE ?")
        params.append(f"%{search.lower()}%")

    where = ("WHERE " + " AND ".join(clauses)) if clauses else ""
    query = f"SELECT * FROM log_entries {where} ORDER BY collected_at DESC LIMIT ?"
    params.append(limit)

    with db.get_conn() as conn:
        rows = conn.execute(query, params).fetchall()
    return jsonify([_row_to_dict(r) for r in rows])


# ── collector health ───────────────────────────────────────────────────────

@app.get("/health")
def get_health():
    """
    Collector health — last poll times, DB row counts, config summary.
    """
    with db.get_conn() as conn:
        status_count = conn.execute("SELECT COUNT(*) FROM status_readings").fetchone()[0]
        log_count    = conn.execute("SELECT COUNT(*) FROM log_entries").fetchone()[0]
        oldest_status = conn.execute(
            "SELECT MIN(collected_at) FROM status_readings"
        ).fetchone()[0]
        oldest_log = conn.execute(
            "SELECT MIN(collected_at) FROM log_entries"
        ).fetchone()[0]

    conn = db.get_esp32_connection_config()
    return jsonify({
        "esp32_ip":              conn["ip"],
        "esp32_port":            conn["port"],
        "esp32_configured":      conn["configured"],
        "poll_status_interval":  config.POLL_STATUS_INTERVAL,
        "poll_logs_interval":    config.POLL_LOGS_INTERVAL,
        "retention_days":        config.RETENTION_DAYS,
        "db_status_rows":        status_count,
        "db_log_rows":           log_count,
        "oldest_status_reading": oldest_status,
        "oldest_log_entry":      oldest_log,
        "last_status_poll":      collector.last_status_poll,
        "last_logs_poll":        collector.last_logs_poll,
        "uptime_seconds":        collector.uptime_state.get("rpi_uptime_seconds", 0),
        "uptime_pending":        collector.uptime_state.get("uptime_pending", False),
        "is_offline":            collector.uptime_state.get("is_offline", False),
    })


# ── entry point (used by main.py / gunicorn) ────────────────────────────────

if __name__ == "__main__":
    app.run(host=config.API_HOST, port=config.API_PORT, debug=False)
