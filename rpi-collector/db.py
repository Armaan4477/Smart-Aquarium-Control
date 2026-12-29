"""
db.py — Database initialisation and helper utilities
"""
import sqlite3
import logging
from config import DB_PATH

log = logging.getLogger(__name__)


def get_conn() -> sqlite3.Connection:
    conn = sqlite3.connect(DB_PATH, timeout=10.0, check_same_thread=False)
    conn.row_factory = sqlite3.Row
    conn.execute("PRAGMA foreign_keys=ON")
    return conn


def init_db():
    """Create tables if they don't already exist."""
    conn = get_conn()
    try:
        with conn:
            conn.execute("PRAGMA journal_mode=WAL")
            conn.executescript("""
            CREATE TABLE IF NOT EXISTS status_readings (
                id               INTEGER PRIMARY KEY AUTOINCREMENT,
                collected_at     TEXT    NOT NULL,          -- ISO-8601 UTC
                esp32_time       TEXT,                      -- timestamp from ESP32 (may be null)
                internal_c       REAL,
                external_c       REAL,
                internal_enabled INTEGER NOT NULL DEFAULT 1,
                external_enabled INTEGER NOT NULL DEFAULT 1,
                relay1           INTEGER NOT NULL DEFAULT 0,
                relay2           INTEGER NOT NULL DEFAULT 0,
                relay3           INTEGER NOT NULL DEFAULT 0,
                override1        INTEGER NOT NULL DEFAULT 0,
                override2        INTEGER NOT NULL DEFAULT 0,
                active_errors    INTEGER NOT NULL DEFAULT 0,
                acknowledged_errors INTEGER NOT NULL DEFAULT 0,
                uptime_seconds   INTEGER,
                uptime_days      INTEGER,
                time_synced      INTEGER NOT NULL DEFAULT 0
            );

            CREATE TABLE IF NOT EXISTS log_entries (
                id           INTEGER PRIMARY KEY AUTOINCREMENT,
                collected_at TEXT    NOT NULL,
                esp32_id     INTEGER,
                esp32_time   TEXT,
                message      TEXT    NOT NULL
            );

            CREATE INDEX IF NOT EXISTS idx_status_collected
                ON status_readings(collected_at);

            CREATE INDEX IF NOT EXISTS idx_logs_collected
                ON log_entries(collected_at);
            CREATE TABLE IF NOT EXISTS collector_state (
                key   TEXT PRIMARY KEY,
                value TEXT NOT NULL
            );

            CREATE TABLE IF NOT EXISTS ip_allowlist (
                id   INTEGER PRIMARY KEY AUTOINCREMENT,
                ip   TEXT    NOT NULL UNIQUE,
                note TEXT    NOT NULL DEFAULT ''
            );
        """)
    finally:
        conn.close()

    log.info("Database initialised at %s", DB_PATH)


def get_state(key: str, default=None):
    """Read a scalar value from the persistent collector_state table.

    Returns *default* when the table does not yet exist (i.e. this is called
    before init_db() has run on a fresh deployment).
    """
    conn = None
    try:
        conn = get_conn()
        row = conn.execute(
            "SELECT value FROM collector_state WHERE key=?", (key,)
        ).fetchone()
        if row is None:
            return default
        return row[0]
    except sqlite3.OperationalError:
        # Table hasn't been created yet — init_db() will create it shortly.
        return default
    finally:
        if conn is not None:
            conn.close()


def set_state(key: str, value) -> None:
    """Write (insert-or-replace) a scalar value into collector_state."""
    conn = get_conn()
    try:
        with conn:
            conn.execute(
                "INSERT INTO collector_state (key, value) VALUES (?, ?)"
                " ON CONFLICT(key) DO UPDATE SET value=excluded.value",
                (key, str(value)),
            )
    finally:
        conn.close()


def get_ip_allowlist() -> list:
    """Return all allowlisted IPs from SQLite."""
    conn = None
    try:
        conn = get_conn()
        rows = conn.execute("SELECT ip, note FROM ip_allowlist ORDER BY id ASC").fetchall()
        return [{"ip": r["ip"], "note": r["note"]} for r in rows]
    except sqlite3.OperationalError:
        return []
    finally:
        if conn is not None:
            conn.close()


def set_ip_allowlist(entries: list) -> None:
    """Replace the IP allowlist in SQLite."""
    conn = get_conn()
    try:
        with conn:
            conn.execute("DELETE FROM ip_allowlist")
            for item in entries:
                ip = str(item.get("ip", "")).strip()
                note = str(item.get("note", "")).strip()
                if ip:
                    conn.execute(
                        "INSERT OR IGNORE INTO ip_allowlist (ip, note) VALUES (?, ?)",
                        (ip, note),
                    )
    finally:
        conn.close()


def purge_old_records(retention_days: int):
    """Delete rows older than retention_days from both tables."""
    cutoff = f"datetime('now', '-{retention_days} days')"
    conn = get_conn()
    try:
        with conn:
            conn.execute(f"DELETE FROM status_readings WHERE collected_at < {cutoff}")
            conn.execute(f"DELETE FROM log_entries    WHERE collected_at < {cutoff}")
    finally:
        conn.close()
    log.debug("Purge complete (retention=%d days)", retention_days)


def _normalize_esp32_host(raw: str) -> str:
    val = (raw or "").strip()
    if val.startswith("http://"):
        val = val[7:]
    elif val.startswith("https://"):
        val = val[8:]
    return val.split("/", 1)[0].strip()


def get_esp32_connection_config() -> dict:
    """Return ESP32 connection settings from SQLite, falling back to config.py/env."""
    import config as cfg

    db_ip = _normalize_esp32_host(get_state("esp32_ip") or "")
    db_port = get_state("esp32_port")
    db_user = (get_state("esp32_user") or "").strip()
    db_pass = get_state("esp32_pass")

    env_ip = _normalize_esp32_host(getattr(cfg, "ESP32_IP", "") or "")
    env_user = (getattr(cfg, "ESP32_USER", "") or "").strip()
    env_pass = getattr(cfg, "ESP32_PASS", "") or ""
    env_port = getattr(cfg, "ESP32_PORT", 82)

    ip = db_ip or env_ip
    try:
        port = int(db_port) if db_port is not None and str(db_port).strip() else int(env_port)
    except (TypeError, ValueError):
        port = 82
    user = db_user or env_user
    password = db_pass if db_pass is not None else env_pass

    configured = bool(ip and user and password)
    if db_ip and db_user and db_pass is not None:
        source = "db"
    elif configured:
        source = "env"
    else:
        source = "unconfigured"

    return {
        "ip": ip,
        "port": port,
        "username": user,
        "password": password,
        "has_password": bool(password),
        "configured": configured,
        "source": source,
    }


def set_esp32_connection_config(ip: str, username: str, password: str = None, port: int = 82) -> dict:
    """Persist ESP32 connection settings into SQLite collector_state."""
    clean_ip = _normalize_esp32_host(ip)
    clean_user = (username or "").strip()
    if not clean_ip:
        raise ValueError("ESP32 IP address is required")
    if not clean_user:
        raise ValueError("ESP32 username is required")
    try:
        clean_port = int(port)
    except (TypeError, ValueError):
        raise ValueError("Invalid port number")
    if clean_port < 1 or clean_port > 65535:
        raise ValueError("Port must be between 1 and 65535")

    current = get_esp32_connection_config()
    if password is not None and password != "":
        clean_pass = str(password)
    elif current.get("password"):
        clean_pass = current["password"]
    else:
        raise ValueError("ESP32 password is required")

    set_state("esp32_ip", clean_ip)
    set_state("esp32_port", clean_port)
    set_state("esp32_user", clean_user)
    set_state("esp32_pass", clean_pass)
    return get_esp32_connection_config()
