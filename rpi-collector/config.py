"""
config.py — Smart Aquarium Collector Configuration
Edit this file to match your network.
"""

# ── ESP32 ──────────────────────────────────────────────────────────────────
ESP32_IP   = "192.168.29.7"
ESP32_PORT = 82   # Dedicated collector API server (Core 0 / emailLoop)

# HTTP Basic Auth credentials (only used if the caller IP is NOT in the
# ESP32 allowedIPs list; the RPi IP 192.168.29.3 is already whitelisted
# so these won't normally be needed, but set them for safety).
ESP32_USER = "Admin"
ESP32_PASS = "Admin"

# ── Polling intervals ──────────────────────────────────────────────────────
POLL_STATUS_INTERVAL = 60   # seconds  — temperature + relay/uptime (db save)
POLL_LOGS_INTERVAL   = 60   # seconds  — system logs
POLL_ERROR_INTERVAL  = 30   # seconds  — error checking & email alerts
PING_INTERVAL        = 10   # seconds  — health check ping

# ── Data retention ─────────────────────────────────────────────────────────
RETENTION_DAYS = 30          # purge records older than this

# ── Collector API server ───────────────────────────────────────────────────
API_HOST = "0.0.0.0"
API_PORT = 5050

# ── Database ───────────────────────────────────────────────────────────────
DB_PATH = "/data/aquarium.db"

# ── Request timeout ────────────────────────────────────────────────────────
REQUEST_TIMEOUT = 10   # seconds

# ── Email configuration ────────────────────────────────────────────────────
SMTP_HOST = "smtp.gmail.com"
SMTP_PORT = 465
EMAIL_SENDER_ACCOUNT = "your-email@gmail.com"
EMAIL_SENDER_PASSWORD = "your-app-specific-password"
EMAIL_RECIPIENT = "recipient@gmail.com"
EMAIL_SUBJECT = "Aquarium Control Logs"

# Notification options:
# "all"         — All emails: periodic status checks (every 90m), system errors, and offline/online alerts
# "alerts_only" — Critical alerts only: system errors and offline/online alerts (no routine status checks)
# "off"         — Disable all email notifications
DEFAULT_EMAIL_MODE = "all"


