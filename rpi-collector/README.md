# Smart Aquarium – RPi Collector

![Platform](https://img.shields.io/badge/platform-Docker-blue.svg)

This directory contains a self-contained Docker service intended to run on a Raspberry Pi or similar local server. It routinely polls the ESP32 controller every 60 seconds and stores all readings in a local SQLite database. It also exposes a REST API on port **5050** for querying historical data from any device on your LAN and acts as a secure reverse-proxy to serve the ESP32 WebUI without cross-origin issues.

---

## Setup & Quick Start

### Option A: Pre-built Image from GHCR (Recommended)

Pre-built `linux/arm64` images (for Raspberry Pi 5 / 64-bit ARM) are published automatically to GitHub Container Registry via [`.github/workflows/docker-publish.yml`](../.github/workflows/docker-publish.yml).

1. **Copy `docker-compose.yml`**: Place [`docker-compose.yml`](docker-compose.yml) in a folder on your Raspberry Pi (e.g. `~/aquarium-collector/`).
2. **Start or Update the Container**:
   ```bash
   # Pull the latest image and start/recreate the container
   docker compose pull && docker compose up -d
   ```
3. **Configure ESP32 Connection in WebUI**: Open `http://<rpi-ip>:5050` in your browser. If no ESP32 IP or credentials are stored yet, the dashboard prompts for your ESP32 IP address, API port (`82`), username, and password and saves them to SQLite (editable anytime under **Device Settings → Docker Settings**).
4. **Monitor Service**:
   ```bash
   # Watch live logs to ensure successful polling
   docker compose logs -f
   ```

### Option B: Build Locally from Source

1. **Transfer Files**: Copy this `rpi-collector/` directory to your Raspberry Pi.
2. **Configure Environment**: Edit `config.py` (see [Configuration](#configuration) section below) or set overrides in `docker-compose.yml`.
3. **Build & Deploy**:
   ```bash
   cd rpi-collector/
   docker build -t ghcr.io/armaan4477/aquarium-collector:latest .
   docker compose up -d
   ```

---

## Configuration

Every setting in [`config.py`](config.py) can be overridden via environment variables in [`docker-compose.yml`](docker-compose.yml) (or edited directly in `config.py` when building locally):

| Key | Default | Notes |
|---|---|---|
| `ESP32_IP` | `""` (empty) | Optional env fallback; primary value configured in WebUI and stored in SQLite |
| `ESP32_PORT` | `82` | Dedicated API server port on ESP32 (editable in WebUI & stored in SQLite) |
| `ESP32_USER` | `""` (empty) | Optional env fallback; ESP32 HTTP Basic Auth username stored in SQLite |
| `ESP32_PASS` | `""` (empty) | Optional env fallback; ESP32 HTTP Basic Auth password stored in SQLite |
| `POLL_LIVE_STATE_INTERVAL` | `5` | Seconds between in-memory live UI state cache refreshes (no DB write) |
| `POLL_STATUS_INTERVAL` | `60` | Seconds between temperature + relay status polls (DB save) |
| `POLL_LOGS_INTERVAL` | `60` | Seconds between retrieving system logs |
| `POLL_ERROR_INTERVAL` | `30` | Seconds between error checks & email alerts |
| `PING_INTERVAL` | `30` | Seconds between health check pings (ESP32 3× = 90s Port 80 fallback) |
| `RETENTION_DAYS` | `30` | Records older than this are automatically purged |
| `API_HOST` | `0.0.0.0` | Bind address for the collector API server |
| `API_PORT` | `5050` | LAN port for the historical query API |
| `DB_PATH` | `/data/aquarium.db` | Path to the SQLite database inside the container |
| `REQUEST_TIMEOUT` | `10` | Seconds before HTTP requests to the ESP32 time out |
| `DEFAULT_EMAIL_MODE` | `off` | First-boot notification level: `all`, `alerts_only`, or `off` (overridden by DB after first save) |
| `DEFAULT_SMTP_HOST` | `smtp.gmail.com` | First-boot SMTP server address (overridden by DB after first save) |
| `DEFAULT_SMTP_PORT` | `465` | First-boot SMTP server port (overridden by DB after first save) |
| `DEFAULT_SMTP_SUBJECT` | `Aquarium Control Logs` | First-boot email subject line (overridden by DB after first save) |

**Note**: ESP32 connection settings (`ESP32_IP`, `ESP32_PORT`, `ESP32_USER`, `ESP32_PASS`), email/SMTP credentials, and Docker WebUI auth/allowlists persist across container rebuilds in the SQLite database (`collector_state` table); `config.py` / environment values are only used as a fallback when nothing has been saved to the DB.

**Note**: If you change environment variables in `docker-compose.yml`, recreate the container with `docker compose up -d` (no rebuild needed). If you are building locally and edit `config.py` directly, rebuild the image first (`docker build -t ghcr.io/armaan4477/aquarium-collector:latest . && docker compose up -d`).

> [!NOTE]
> ESP32 connection settings and email/SMTP settings saved via the Web Dashboard are stored in the SQLite database and take immediate effect. Only the polling intervals, `API_PORT`, `DB_PATH`, `REQUEST_TIMEOUT`, and `RETENTION_DAYS` values require recreating the container (or rebuilding when edited directly in `config.py`).

---

## Email Notifications

The collector includes a flexible SMTP reporting engine that can deliver health summaries and critical alarms. Email notification preferences and full SMTP credentials (sender, app password, recipient, server host, port) can be configured and tested directly from the Collector Web Dashboard, persisting across container rebuilds and restarts in the SQLite database (`collector_state` table).

### In-Dashboard SMTP Configuration

Rather than hardcoding credentials into files, you can configure your email provider directly in the Web Dashboard:
- **Sender Email Account**: The email address used to send alerts (e.g., `aquarium.sender@gmail.com`).
- **Sender App Password**: App-specific password (for Gmail, generate an App Password with 2-Step Verification enabled).
- **Recipient Email**: Where alert and status emails are delivered.
- **SMTP Host & Port**: Defaults to `smtp.gmail.com` on port `465` (SSL) or port `587` (STARTTLS).
- Click **Save Email Settings** to save credentials persistently to the SQLite database.

### Notification Levels

| Mode | Description | Included Notifications |
|---|---|---|
| **All Emails (`all`)** | Complete reporting | Routine status reports (configurable interval, default 90m), critical error alerts, and ESP32 offline/online notifications. |
| **Alerts Only (`alerts_only`)** | Essential alarms only | Critical sensor/RTC errors and ESP32 offline/online notifications. Suppresses routine status reports. |
| **Custom (`custom`)** | Fine-grained control | Individual categories toggled independently (resolved automatically when using the granular toggles). |
| **Off (`off`)** | Complete silence | Disables all outgoing email notifications entirely. |

### Granular Category Control

You can also customize individual notification categories independently:
- **Periodic Status Checks (`status_checks`)**: Dispatches a comprehensive telemetry report according to your configured interval (customizable in minutes via the Web UI, default 90 minutes) detailing water/ambient temperatures (or `Disabled` if a sensor is turned off on the ESP32), relay runtimes, and collector health.
- **System & Sensor Errors (`errors`)**: Sends immediate alerts if a DS18B20 temperature sensor fails, an I2C communication fault occurs, or an RTC error is detected.
- **ESP32 Offline / Online Alerts (`offline`)**: Alerts you when the ESP32 stops responding to health checks or recovers connectivity.

*Preferences modified in the Web UI are persisted in the SQLite database (`collector_state` table) and will persist across container rebuilds and restarts.*

### On-Demand Test Email

To verify your SMTP configuration without waiting for a scheduled report or inducing a sensor fault:
- Click the **Send Test Email** button under the Email Notifications card on the Web Dashboard.
- Alternatively, send a POST request to `/api/email_test`:
  ```bash
  curl -X POST http://<rpi-ip>:5050/api/email_test
  ```

### Offline Email Queuing

If the Raspberry Pi loses internet connectivity at the moment an email is triggered, the message is automatically queued in memory. A background retry thread checks every 15 seconds and drains the queue as soon as connectivity is restored — no emails are silently lost during transient network outages.

---

## Data Management

The SQLite database is stored in `rpi-collector/data/aquarium.db` (bind-mounted into the container). This ensures your data survives container restarts and image rebuilds. 

It's highly recommended to back up this database periodically:
```bash
cp rpi-collector/data/aquarium.db ~/aquarium-backup-$(date +%F).db
```

---

## REST API Endpoints

The collector exposes a local API for data visualization and querying. All endpoints are served from `http://<rpi-ip>:5050`.

### Temperature & Sensor Data

| Method | Path | Description |
|---|---|---|
| `GET` | `/temperature/latest` | Most recent reading (temps + sensor enable states + relays + errors) |
| `GET` | `/temperature?limit=N&since=ISO` | Historical readings |
| `GET` | `/temperature/range?hours=N` | Min / max / avg temps over last N hours |

**Example response – `/temperature/latest`**
```json
{
  "id": 142,
  "collected_at": "2026-05-25T13:55:00Z",
  "esp32_time": "25/05/2026 19:25:00",
  "internal_c": 26.50,
  "external_c": 24.10,
  "internal_enabled": true,
  "external_enabled": true,
  "relay1": 1,
  "relay2": 1,
  "relay3": 0,
  "override1": 0,
  "override2": 0,
  "active_errors": 0,
  "acknowledged_errors": 0,
  "uptime_seconds": 86400,
  "uptime_days": 1,
  "time_synced": 1,
  "is_offline": false,
  "uptime_pending": false,
  "docker_disabled": false
}
```

*Note: In the API payload, `internal_c` represents the Water Temperature, and `external_c` represents the Ambient Temperature. If a sensor is disabled or in an active error state, its temperature value is returned as `null` to prevent displaying stale data.*

### Relays, Overrides & Errors

| Method | Path | Description |
|---|---|---|
| `GET` | `/relays/latest` | Current relay / override / error snapshot |
| `GET` | `/relays?limit=N&since=ISO` | Historical snapshots |

### System Logs

| Method | Path | Description |
|---|---|---|
| `GET` | `/logs` | Serves the System Logs WebUI page (`logs.html`) |
| `GET` | `/api/logs?limit=N` | Latest N archived SQLite log entries (max 1000) |
| `GET` | `/api/logs?since=ISO` | Entries after a datetime |
| `GET` | `/api/logs?search=TEXT` | Substring search on message |
| `GET` | `/api/esp32/logs` | Live ESP32 ring-buffer logs fetched on demand from port 82 |

### Collector Health, Auth & Management

| Method | Path | Description |
|---|---|---|
| `GET` | `/health` | Poll times, DB row counts, local ESP32 uptime state, configuration state |
| `POST` | `/api/force_refresh` | Manually force a fresh poll of status and logs from ESP32 |
| `GET` | `/api/live_status` | Cached ESP32 live status snapshot refreshed by `collector.py` every 5s (zero ESP32 hit) |
| `GET` | `/api/temp_schedules/cached` | Cached ESP32 temporary schedules refreshed when `temp_schedule_version` changes (zero ESP32 hit) |
| `GET` / `POST` | `/api/esp32_connection` | Read or save SQLite-backed ESP32 IP, port, username, and password (never exposes password) |
| `GET` | `/api/config` | Frontend configuration (ESP32 IP, port 82, and `esp32_configured` flag) |
| `GET` / `POST` | `/api/authConfig` | Docker-local HTTP Basic Auth settings (stored in SQLite) |
| `GET` / `POST` | `/api/ipAllowlist` | Docker-local IP allowlist (auto-saved in SQLite) |
| `GET` | `/api/email_config` | Returns current email notification mode (`all`, `alerts_only`, `custom`, `off`), categories, and recipient |
| `POST`| `/api/email_config` | Updates notification mode (`all`, `alerts_only`, `custom`, `off`) or individual categories |
| `POST`| `/api/email_test` | Dispatches an immediate test email to verify SMTP configuration |
| `GET` | `/api/maintenance` | Return maintenance mode status (active state and until time) |
| `POST`| `/api/maintenance` | Update maintenance mode (start or stop) |
| `POST` | `/api/esp32/webui` | Temporarily enable/disable the ESP32's Port 80 WebUI (`5m`, `10m`, `30m`, `1H`, `Never`) |
| `GET` / `POST` | `/api/esp32/wavemaker`, `/api/esp32/wavemaker/save` | Read or save precomputed ESP32 Wavemaker periodic interval settings |
| `GET` / `POST` | `/api/esp32/feeding/config` | Read or save ESP32 Feeding Mode duration (`1–30` minutes) |
| `GET` | `/api/esp32/backup` | Download `aquarium_complete_backup.json` (all ESP32 configs + Docker auth, allowlist & email settings) |
| `POST` | `/api/esp32/restore/check`, `/api/esp32/restore` | Validate or restore a complete or ESP32-only backup (ESP32-only uploads reset Docker sections to blank/defaults) |
| `POST` | `/api/esp32/ota_cancel` | Cancel a pending scheduled OTA firmware update (midnight or no-schedule-active) on the ESP32 |
| `GET` | `/api/esp32/ota/online_check` | On-demand check of the latest firmware artifact on GHCR (`aquarium-firmware`) |
| `POST` | `/api/esp32/ota/online_update` | On-demand download + SHA-256 verification from GHCR and OTA flash to ESP32 |
| `GET` | `/api/errors/status` | Cached ESP32 active and acknowledged error bitmasks for dashboard banners |
| `ANY` | `/api/esp32/*` | Dedicated on-demand JSON/OTA/control forwarding to ESP32 port 82 |
---

## ESP32 Integration & Multi-Page WebUI

The data collector communicates exclusively with the ESP32's dedicated **port 82** HTTP API (`apiHttpServer`)—never relying on HTML proxying or external cloud CDNs:
- **Background Collector (`collector.py`):** Polls `/api/ping` every **30 seconds** (matching the ESP32's 3× missed-ping / 90s Port 80 fallback window), `/api/status` every **5 seconds** (`POLL_LIVE_STATE_INTERVAL`) for the in-memory live UI cache (and immediately refreshes logs or cached temporary schedules when `last_log_id` or `temp_schedule_version` changes), `/api/status` + `/api/logs` every 60 seconds for SQLite history, and error/email checks every 30 seconds. Uptime is calculated locally in Docker and ticked in real time on the dashboard.
- **Multi-Page Offline WebUI (`static/`):** Mirrors the ESP32 WebUI's Material-style layout, dark/light theme (with AMOLED pure-black mobile dark mode), yellow unsaved-change indicators (`initDirtyTracker`), auto-hiding single-sensor card layout, live header RTC clock, streaming OTA upload progress (**Update Now**, **Update When No Schedule Active**, **Schedule for Midnight**, Local `.bin` and Online GHCR updates) + pending update cancel, and complete page hierarchy (`/`, `/tempschedules`, merged `/mainSchedules` with collapsible Light/Air Pump & Wavemaker Settings sub-sections and unified schedule list, `/devicesettings`, `/logs`, and Device Settings sub-pages including `/feedingctrl`), plus a first-run ESP32 connection prompt on `/` and ESP32 connection management in `/dockerConfig`. Live-state pages (`index.html`, `displayctrl.html`, `tempcontrol.html`, `logs.html`, `tempschedules.html`, `docker_config.html`, `ota.html`, `feedingctrl.html`, `ntp_settings.html`) auto-update exclusively from Docker-local cached endpoints without continuous browser-to-ESP32 polling.
- **Complete System Backup & Restore (`/backuprestore`):** Exporting from Docker produces `aquarium_complete_backup.json` (all ESP32 EEPROM configs plus `dockerAuthConfig`, `dockerAllowedIPs`, `dockerEmailConfig`, and `dockerEsp32Connection` from SQLite). Uploading an ESP32-only `aquarium_backup.json` restores all ESP32 sections, resets Docker auth, IP allowlist, and SMTP settings to blank/defaults, and preserves the existing ESP32 connection link unless `dockerEsp32Connection` is provided.
- **Docker-Local Auth & IP Allowlist:** Managed via `/authconfig` and stored in SQLite (`collector_state` + `ip_allowlist`), independent of the ESP32's port 80 auth settings.
