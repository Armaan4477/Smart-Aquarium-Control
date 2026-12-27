"""
config.py — Smart Aquarium Collector Configuration
Settings can be overridden via environment variables in docker-compose.yml,
or edited directly when building locally.
"""

import os

# ── ESP32 ──────────────────────────────────────────────────────────────────
ESP32_IP   = os.environ.get("ESP32_IP", "192.168.29.7")
ESP32_PORT = int(os.environ.get("ESP32_PORT", 82))   # Dedicated collector API server (Core 0 / emailLoop)

# HTTP Basic Auth credentials (only used if the caller IP is NOT in the
# ESP32 allowedIPs list; the RPi IP 192.168.29.3 is already whitelisted
# so these won't normally be needed, but set them for safety).
ESP32_USER = os.environ.get("ESP32_USER", "Admin")
ESP32_PASS = os.environ.get("ESP32_PASS", "Admin")

# ── Polling intervals ──────────────────────────────────────────────────────
POLL_STATUS_INTERVAL = int(os.environ.get("POLL_STATUS_INTERVAL", 60))   # seconds  — temperature + relay status (db save)
POLL_LOGS_INTERVAL   = int(os.environ.get("POLL_LOGS_INTERVAL", 60))     # seconds  — system logs
POLL_ERROR_INTERVAL  = int(os.environ.get("POLL_ERROR_INTERVAL", 30))    # seconds  — error checking & email alerts
PING_INTERVAL        = int(os.environ.get("PING_INTERVAL", 30))          # seconds  — health check ping (ESP32 3x = 90s timeout)

# ── Data retention ─────────────────────────────────────────────────────────
RETENTION_DAYS = int(os.environ.get("RETENTION_DAYS", 30))               # purge records older than this

# ── Collector API server ───────────────────────────────────────────────────
API_HOST = os.environ.get("API_HOST", "0.0.0.0")
API_PORT = int(os.environ.get("API_PORT", 5050))

# ── Database ───────────────────────────────────────────────────────────────
DB_PATH = os.environ.get("DB_PATH", "/data/aquarium.db")

# ── Request timeout ────────────────────────────────────────────────────────
REQUEST_TIMEOUT = int(os.environ.get("REQUEST_TIMEOUT", 10))             # seconds

# ── Email ──────────────────────────────────────────────────────────────────
# SMTP credentials and notification mode are stored persistently in the
# database and managed entirely through the web UI (System Settings →
# Email Notifications).  The values below are only used as a last-resort
# fallback on the very first boot before anything has been saved to the DB.
#
# Notification mode options:
#   "all"         — Periodic status checks + error & offline alerts
#   "alerts_only" — Error & offline alerts only (no routine status checks)
#   "off"         — All email notifications disabled
DEFAULT_EMAIL_MODE             = os.environ.get("DEFAULT_EMAIL_MODE", "off")
DEFAULT_EMAIL_INTERVAL_MINUTES = int(os.environ.get("DEFAULT_EMAIL_INTERVAL_MINUTES", 90))
DEFAULT_SMTP_HOST              = os.environ.get("DEFAULT_SMTP_HOST", "smtp.gmail.com")
DEFAULT_SMTP_PORT              = int(os.environ.get("DEFAULT_SMTP_PORT", 465))
DEFAULT_SMTP_SUBJECT           = os.environ.get("DEFAULT_SMTP_SUBJECT", "Aquarium Control Logs")

# ── Online ESP32 Firmware OTA (GHCR OCI Artifact) ──────────────────────────
# Used strictly on-demand when the user clicks "Online Update" on /ota.
FIRMWARE_GHCR_REPO = os.environ.get("FIRMWARE_GHCR_REPO", "armaan4477/aquarium-firmware")
FIRMWARE_GHCR_TAG  = os.environ.get("FIRMWARE_GHCR_TAG", "latest")


