# Smart Aquarium Control - Version History

This document outlines the major version rewrites, feature additions and historical progress of the Smart Aquarium Control project.

---

## v21.x (Dec 2026)

### v21.3.1 (29 Dec 2026) *(Current)*
- **Configurable Feeding Mode & Feeding Control (`automation/`, `rpi-collector/`)**:
  - Replaced the fixed 5-minute Feeding Mode lock with a persistent `FeedingConfig` EEPROM struct (`FEEDING_CONFIG_ADDR`, `1–30` minutes, default `5`) in `automation/automation.ino`, and exposed `GET`/`POST /api/feeding/config` on ESP32 ports 80 & 82 plus `/api/esp32/feeding/config` in `rpi-collector/api.py`.
  - Added the **Feeding Control** page (`automation/page_feeding_ctrl.h` & `rpi-collector/static/feedingctrl.html`) under **Device Settings → Hardware Setup** featuring a 4-stop preset slider (`5m`, `10m`, `15m`, `30m`), clickable preset ticks, and a synchronized numeric textbox (`1–30` minutes max) with yellow unsaved-change indicators.
  - Updated both dashboards (`automation/page_main.h`, `rpi-collector/static/index.html`, `rpi-collector/static/app.js`) and ESP32 WebSocket / `/relay/status` / `/api/status` payloads to display the configured `Feeding Mode (Xm)` duration, live countdown timer, and paused `WaveMaker`/`Air Pump` button states.
- **Merged Main Schedules & Wavemaker Settings (`automation/`, `rpi-collector/`)**:
  - Merged Wavemaker periodic interval configuration into **Main Schedules** (`automation/page_main_schedules.h` & `rpi-collector/static/main_schedules.html`) using two collapsible hidden-menu sub-sections (**Light & Air Pump Schedule** and **Wavemaker Settings**) above a unified **Configured Schedules** list with `All`, `Light & Air Pump`, and `WaveMaker` filter pills.
  - Rendered generated **WaveMaker (`Interval`)** slots directly in the main schedule list without Activate/Deactivate/Edit/Delete buttons, displaying an **Adjust in Wavemaker Settings** action that expands and scrolls to the Wavemaker Settings sub-section.
  - Removed the standalone `/wavemaker` page (`page_wavemaker.h`, `wavemaker.html`), `/wavemaker` route redirects, and the **Wavemaker Control** entry from Device Settings.
- **Backup & Restore Updates (`automation/`, `rpi-collector/`)**:
  - Added mutex-protected export, `is<JsonObject>()` validation, and EEPROM restore for `feedingConfig` alongside `wavemakerConfig` in `automation/automation.ino` (`expected[]` and `dockerOnlyKeys[]` updated in `handleRestoreCheck()`).
  - Included `dockerEsp32Connection` (ESP32 IP, port, username, password) in Docker's complete backup export/restore (`_export_docker_backup_fields()` / `_restore_docker_backup_fields()` in `rpi-collector/api.py`, preserving the existing connection link when omitted) and added `dockerEsp32Connection` stripping in `automation/page_backup_restore.h`.
  - Updated `automation/page_backup_restore.h` and `rpi-collector/static/backup_restore.html` with friendly section labels (`feedingConfig (Feeding Control)`, `wavemakerConfig (Wavemaker Settings)`, `dockerEsp32Connection (Docker ESP32 Connection)`, etc.) and a **Backup Compatibility Notice** modal when restoring backups with missing or ignored fields even on matching firmware versions.
- **Docker Live-State Auto-Updates (`automation/`, `rpi-collector/`)**:
  - Extended ESP32 `/api/status` with `internal_raw`, `external_raw`, `internal_offset`, `external_offset`, `display_on`, `display_override_mode`, `display_sensor_mode`, `display_brightness`, `temp_schedule_version`, `ota_pending_mode`, and `last_log_id`.
  - Added `POLL_LIVE_STATE_INTERVAL = 5`s in `rpi-collector/config.py`, `_poll_live_state()` + automatic log/temp-schedule cache refreshes in `rpi-collector/collector.py`, and Docker-local cached endpoints (`GET /api/live_status`, `GET /api/temp_schedules/cached`) in `rpi-collector/api.py`.
  - Added shared visibility-aware local polling (`startLocalLivePoll`, `startLocalResourcePoll`) in `rpi-collector/static/theme.js` and wired automatic live-state updates across `app.js`, `displayctrl.html`, `tempcontrol.html`, `logs.html`, `tempschedules.html`, `docker_config.html`, `ota.html`, `feedingctrl.html`, and `ntp_settings.html` with zero continuous browser-to-ESP32 polling.
- **SQLite-Backed Docker ESP32 Connection Setup (`rpi-collector/`)**:
  - Removed hardcoded `ESP32_IP`, `ESP32_USER`, and `ESP32_PASS` defaults from `rpi-collector/config.py` and `rpi-collector/docker-compose.yml` (keeping env vars as optional fallbacks).
  - Added `get_esp32_connection_config()` / `set_esp32_connection_config()` in `rpi-collector/db.py`, `GET`/`POST /api/esp32_connection` in `rpi-collector/api.py`, dynamic URL/HTTP Basic Auth resolution across `collector.py` and `api.py`, a first-run **Connect to ESP32 Controller** modal on `index.html`, and an **ESP32 Connection Settings** editor card in `docker_config.html`.

### v21.3.0 (27 Dec 2026)
- **Idle / No-Schedule-Active OTA Updates (`automation/`, `rpi-collector/`)**:
  - Replaced `bool pendingScheduledUpdate` with `OtaScheduleMode` (`OTA_SCHED_NONE`, `OTA_SCHED_MIDNIGHT`, `OTA_SCHED_IDLE`) in `automation/automation.ino`, and added `hasActiveEquipmentSchedule()` to block deferred idle reboots while any Main Schedule (including overnight wrap), Wavemaker ON cycle slot, enabled Temporary Schedule, or Feeding Mode is active (ignoring the OLED Display Schedule and physical override switches).
  - Updated `handleOtaUpload()` (`/update?schedule=idle`), `handleOtaStatus()` (`pendingMode`, `scheduleActive`), `handleCancelScheduledOta()`, and the 1-second loop in `automation/automation.ino` to either apply immediately (`OK_REBOOT`) when idle or automatically trigger the firmware switch once all equipment schedules and Feeding Mode finish.
  - Added the **Update When No Schedule Active** button and mode-aware pending banners to `automation/page_ota.h` and `rpi-collector/static/ota.html` (across both Local `.bin` and Online GHCR update modes).
- **Online GHCR Firmware Updates (`rpi-collector/`)**:
  - Added on-demand GHCR OCI firmware checking (`GET /api/esp32/ota/online_check`) and SHA-256-verified download and streaming OTA flashing (`POST /api/esp32/ota/online_update`) in `rpi-collector/api.py`, `rpi-collector/config.py`, and `rpi-collector/static/ota.html`.

### v21.2.1 (27 Dec 2026)
- **Wavemaker Periodic Interval Control (`automation/`, `rpi-collector/`)**:
  - Replaced Relay 1 (`WaveMaker`) daily main schedule execution with a dedicated periodic interval engine (`WavemakerConfig` stored at `WAVEMAKER_CONFIG_ADDR` in EEPROM, precomputing up to `240` `{onMinuteOfDay, offMinuteOfDay}` cycles on Save across active Start/End time windows, including overnight wrap, so power loss preserves exact schedule timings).
  - Kept Temporary Schedules unchanged for all relays (including WaveMaker), removed WaveMaker from the Main Schedules relay dropdown (preserving deletion for any leftover legacy Relay 1 schedules), guarded `POST /schedule/add` & `POST /schedule/edit` against `relay == 1`, and added an info banner linking to `/wavemaker`.
  - Added the **Wavemaker Control** page (`automation/page_wavemaker.h` & `rpi-collector/static/wavemaker.html`) under **Device Settings -> Hardware Setup** on both UIs, plus `GET`/`POST /api/wavemaker` on ESP32 ports 80 & 82 (`max_uri_handlers = 68`), `/api/esp32/wavemaker` + `/api/esp32/wavemaker/save` in `rpi-collector/api.py`, live cycle preview, Stored Cycle Schedule display, and yellow unsaved-change indicators (`.changed-indicator` / `.changes-pending`).
- **Cross-Compatible Complete System Backup & Restore (`automation/`, `rpi-collector/`)**:
  - Added `wavemakerConfig`, zero-heap JSON string escaping (`jsonEscapeCopy`), zero-initialized day arrays, clamped `overrideMode`, and safe `displaySchedule.enabled` fallback in `automation/automation.ino`, and bumped `httpBodyBuf` and `sharedLargeJsonAlloc` to `16 KB`.
  - Updated ESP32 `handleRestoreCheck()` and `page_backup_restore.h` (`stripDockerBackupFields`) so uploading Docker's complete backup directly to the ESP32 cleanly skips Docker-only keys (`backupType`, `dockerAuthConfig`, `dockerAllowedIPs`, `dockerEmailConfig`) without failing.
  - Updated Docker `rpi-collector/api.py` & `rpi-collector/static/backup_restore.html` to export **`aquarium_complete_backup.json`** (ESP32 configs + Docker auth, IP allowlist & collector SMTP configs), fix backup validation feedback (`backupVersion`, `currentVersion`, `versionMismatch`, `missingFields`, `dockerResetFields`, `ignoredFields`), and reset omitted Docker sections to blank/defaults when an ESP32-only `aquarium_backup.json` is uploaded to Docker.

### v21.1.2 (23 Dec 2026)
- **OTA Scheduling Cancellation, OLED Protection & I2C Optimization (`automation/`, `rpi-collector/`)**:
  - Added `POST /api/ota_cancel` and Cancel Scheduled Update UI, streaming OTA upload/flash progress with auto-refresh after reboot, and dedicated `"OTA UPDATE / IN PROGRESS..."` screen on the OLED.
  - Deduplicated SH1106 I2C OLED updates in `updateOLED()` and `mainControlLoop()` (`resolveOledLayout`, formatted 1-decimal slot comparison, separated contrast vs pixel changes, single blanking on OFF, and OTA/blink isolation).
  - Enabled immediate Port 80 WebUI startup when Access Point mode is active, re-enabled ESP32 hardware brownout reset after setup, and documented architectural rules in `AGENTS.md`.
- **Dashboard & UI Parity (`automation/page_main.h`, `rpi-collector/static/`)**:
  - Added real-time client uptime and header RTC clock ticking, cached `/api/errors/status` dynamic error/acknowledgement banners with named error labels, Sensor Control auto-saving toggles, `initDirtyTracker` yellow unsaved-change indicators across subpages, Wi-Fi status SSID/RSSI forwarding, AMOLED pure-black mobile dark mode (`<= 768px`), ESP32-matched back buttons, and auto-hiding single-sensor temperature card layout with scaled typography across both dashboards.

### v21.0.1 (23 Dec 2026)
- **ArduinoJson `StaticJsonAllocator` OOM Fix (`automation/automation.ino`)**:
  - Defined `#define ARDUINOJSON_POOL_CAPACITY 16` before `#include <ArduinoJson.h>` so ArduinoJson v7 variant pools fit within `StaticJsonAllocator<512/1024>` on 32-bit ESP32, fixing `"Invalid request"` / `"Invalid JSON"` errors across schedule add/edit/update, display control, and other JSON POST endpoints.
  - Added `.isNull()` guards in `handleEditSchedule()` and bumped `StaticJsonAllocator` capacities for `handleGetEmailConfig`, `handleGetAutoRebootConfig` (`1024`), and `handleSaveIpAllowlist` (`2048`).
  - Updated `handleOtaStatus()` to return `version`, `date`, `canRollback`, and `pendingUpdate`.
- **Dynamic Port 80 Lifecycle & Full Port 82 API (`automation/automation.ino`)**:
  - Expanded `apiHttpServer` (port 82, `max_uri_handlers = 64`, `stack_size = 8192`) with all 55 equipment, schedule, display, calibration, network, backup/restore, and OTA (`/update`) routes, bypassing browser Basic Auth on port 82.
  - Implemented 3× 30s (90s) Docker connection tracking: at boot and runtime, Port 80 (`httpServer`) and WebSockets (`port 81`) stay stopped while Docker is connected to free heap/stack memory, and start automatically after 3 missed 30s pings (or immediately when Docker integration is disabled / in AP setup mode).
  - Added `POST /api/webui/override` for timed Port 80 overrides (`5m`, `10m`, `30m`, `1H`, `Never`).
- **Multi-Page Offline Docker WebUI & SQLite Auth (`rpi-collector/`)**:
  - Replaced `/proxy/<path>` with dedicated on-demand `/api/esp32/*` routes targeting port 82 (`PING_INTERVAL = 30`s), and updated `collector.py` uptime increment to `config.PING_INTERVAL`.
  - Added Docker-local HTTP Basic Auth & IP Allowlist middleware in `api.py` + `db.py` (with proper SQLite connection closing, WAL init in `init_db()`, `::ffff:` IPv4 normalization, and auto-saving `/authconfig` UI).
  - Redesigned `rpi-collector/static/` into a 100% offline, multi-page WebUI matching the ESP32 theme, button/temperature card styles, live header RTC clock, detailed Chart.js temperature graph (with dynamic Y-axis precision, downsampling, and day-boundary pills), unified Email sender selector (Docker vs ESP32 vs Off), and categorized Device Settings.

## v20.x (Jul - Dec 2026)

### v20.10.0 (21 Dec 2026)
- **Static Memory & Heap Exhaustion Fixes (`automation/automation.ino`)**:
  - Replaced `WebServer` on ports 80 and 82 with ESP-IDF's `esp_http_server` (`esp_http_server.h`), streaming request bodies via `httpd_req_recv()` into fixed buffers (including `/api/restore`, `/api/restore/check`, and multipart `/update` OTA uploads) with zero `String` allocations.
  - Added a custom `StaticJsonAllocator<N>` for ArduinoJson 7 so all 23 `JsonDocument` instances use stack or shared static pools instead of the heap.
  - Removed remaining Arduino `String` allocations in `storeLogEntry`, `sendEmailWithLogs`, error clearing, auto-reboot config, and Wi-Fi status formatting.
  - Converted `sensorTask` (8 KB), `controlTask` (10 KB), and all 6 FreeRTOS mutexes to static allocation (`xTaskCreateStaticPinnedToCore`, `xSemaphoreCreateMutexStatic`).
- **Backup & Restore Completeness**:
  - Added `displaySchedule.enabled` to `handleBackup()` and `handleRestore()`, and set `sensorCalibration.magic = 0xC1` during restore so per-sensor enable/disable flags persist across reboot on freshly erased devices.
- **Guided Initial Setup (`/setup`, `automation/page_setup.h`)**:
  - Updated `GET /` to redirect to `/setup` when no home Wi-Fi credentials are stored (with `/?dashboard=1` bypass).
  - Added `/setup` landing page with **Follow Guided Setup**, **Wi-Fi Config**, **Backup & Restore**, and **Go to Dashboard** actions.
  - Implemented the 5-step guided setup wizard (Wi-Fi, Device Access Management, Schedules, Sensor Settings, Email Settings) with per-step **Next** (saves) / **Skip** (keeps defaults), AP kept active throughout, and a completion modal that shows the connected home Wi-Fi IP and triggers a background reboot on **Go to IP Address** or **Close**.

### v20.9.1 (10 Dec 2026)
- **OLED Sensor Display Override & Brightness Control**:
  - Added `sensorDisplayMode` (`0 = Dynamic`, `1 = Force Water`, `2 = Force Ambient`, `3 = Force Both`) and `sensorModeMagic` (`0xD2`), plus `brightness` (`10%–100%` in 10% steps) and `brightnessMagic` (`0xB1`) inside `DisplaySchedule` while preserving the 24-byte EEPROM layout and migrating existing display schedules safely.
  - Updated `updateOLED()` and `drawOledSingleSensor()` so users can force single-sensor full-screen layouts (`Force Water` / `Force Ambient`), force the 50/50 split (`Force Both`), keep `Dynamic` auto-layout, and adjust SH1106 OLED contrast (`display.setContrast()`).
  - Updated Display Control (`/displayctrl`) with **Display Power Override** (`Follow Schedule`, `Force ON`, `Force OFF`), **Sensor Display Override** (`Dynamic`, `Force Water`, `Force Ambient`, `Force Both`), and a **Display Brightness** (`10%–100%`) slider, plus Backup/Restore support and updated READMEs.

### v20.9.0 (10 Dec 2026)
- **Dual DS18B20 Temperature Architecture & Humidity Removal**:
  - Replaced the ambient DHT22 (`GPIO 27`) sensor and `DHTesp` driver with a second DS18B20 OneWire bus (`EXTERNAL_ONE_WIRE_BUS` on `GPIO 27`) using a shared non-blocking 2-phase poller (`pollDs18b20Channel`).
  - Removed humidity tracking, calibration offsets, UI cards/charts, and email fields across the ESP32 firmware (`automation/`) and the RPi Docker collector (`rpi-collector/`).
- **Per-Sensor Enable/Disable & Sensor Control**:
  - Added `internalEnabled` and `externalEnabled` flags (plus `magic`/`reserved` fields) inside `CalibrationData` while preserving the 12-byte EEPROM layout and migrating legacy offsets safely.
  - Renamed **Sensor Calibration** to **Sensor Control** (`/tempcontrol`), adding individual enable/disable toggles for Water and Ambient sensors, `Disabled` UI/email states, and automatic error clearing when a sensor is disabled.
  - Updated Backup/Restore and `/api/status` (`internal_enabled`, `external_enabled`) plus the RPi Collector (`db.py`, `collector.py`, `api.py`, `mailer.py`, dashboard UI) to support per-sensor enable/disable states.
- **Dynamic OLED Layout**:
  - Updated `updateOLED()` so when only one sensor is enabled, it automatically expands to fill the full `128x64` display with larger typography (`textSize = 4`, stepping to `3` for 5+ character values), while keeping the 50/50 split when both sensors are enabled or disabled (`OFF`).

### v20.7.0 – v20.8.0 (Nov 2026)
- Bug fixes and UI refinements across ESP32 firmware and RPi collector.

### v20.6.0 (16 Nov 2026)
- **ESP32 Core Stability & Zero-Heap Rewrite**:
  - **Zero-Heap Telemetry & Broadcasts**: Replaced dynamic `String` allocations across all hot telemetry paths (`broadcastRelayStates`, `webSocketEvent`, `handleApiStatus`, `handleRelayStatus`) with fixed stack buffers and `snprintf`, preventing FreeRTOS heap fragmentation and out-of-memory crashes.
  - **Thread-Safe FreeRTOS Concurrency**: Synchronized shared state across Core 0 and Core 1 using `stateMutex`. Decoupled WebSocket transmissions to execute strictly within Core 1 (`wsBroadcastPending`), eliminating multi-core race conditions and crashes in `WebSocketsServer`.
  - **I2C Bus Synchronization & Dirty Frame Tracking**: Protected `Wire` operations across the SH1106 OLED and DS1307 RTC with `i2cMutex`. Display frames are only transmitted over I2C when values, blink states, or power settings change, cutting bus traffic by >95% and eliminating I2C bus deadlocks.
  - **Non-Blocking State Machines**: Converted the 3-second blocking Relay 2 light color-cycling loop into a non-blocking `LightStrobe` state machine. Converted DS18B20 OneWire temperature conversion to a 2-phase non-blocking cycle (750 ms async wait), eliminating false -127°C reading dropouts and spurious alarms.
  - **In-Memory Static Log Ring Buffer**: Replaced flash-thrashing `/logs.json` file deserialization with a thread-safe in-memory static ring buffer. Logs stream directly to HTTP clients with zero heap churn and flush to LittleFS periodically.
  - **Absolute Physical Switch Priority**: Re-engineered `syncRelayHardware()` so physical toggle switches take immediate hardware control over relays, guaranteeing pump and light activation regardless of Feeding Mode or active schedules.
  - **ArduinoJson 7**: Modernized JSON serialization and deserialization across all Web and API routes to ArduinoJson 7 `JsonDocument`.
- **RPi Collector Email Notification Overhaul**:
  - **In-Dashboard SMTP Configuration**: Converted hardcoded credentials into fully dynamic, user-managed settings directly in the WebUI (Sender Account, App Password, Recipient Email, SMTP Host & Port), persistently stored in the SQLite database (`collector_state` table).
  - **Selectable Notification Modes**: Added distinct notification levels (`All Emails`, `Alerts Only`, `Custom`, `Disabled`):
    - `All Emails`: Sends all emails (routine 90-minute status checks, hardware/sensor error alerts, and ESP32 offline/online alerts).
    - `Alerts Only`: Critical alerts only (sensor failures, RTC faults, WiFi dropouts, and device offline/online alerts; suppresses routine 90-minute status checks).
    - `Custom`: Individual category toggles that resolve automatically to the nearest named mode.
    - `Disabled`: Disables all automated email notifications.
  - **Changed Default Email Mode**: `DEFAULT_EMAIL_MODE` in `config.py` now defaults to `off` instead of `all`, preventing startup errors before SMTP credentials are configured.
  - **Granular Category Toggles**: Added support for individual category preferences (`status_checks`, `errors`, `offline`) using toggle switches matching the dashboard UI style.
  - **On-Demand Test Email with Timeout Guarding**: Added `POST /api/email_test` and an in-UI **Send Test Email** button with explicit socket connection timeouts (preventing Gunicorn worker crashes) and detailed diagnostics for Google App Password errors.
  - **Offline Email Queuing with Auto-Retry**: Emails that cannot be delivered due to internet unavailability are queued in memory and automatically drained by a background retry thread (every 15 seconds) once connectivity is restored.
  - **Clean & Robust UI**: Removed all emojis for a clean, professional aesthetic, eliminated pointer-events UI lockouts, and added a Show/Hide password toggle.
  - **Config Housekeeping**: Renamed `config.py` SMTP keys to `DEFAULT_SMTP_HOST`, `DEFAULT_SMTP_PORT`, `DEFAULT_SMTP_SUBJECT` to reflect their first-boot-only role. Added `DB_PATH` and `REQUEST_TIMEOUT` constants.

### v20.5.2 (13 Sep 2026)
- **External RTC Integration**: Migrated primary timekeeping to a DS1307 external RTC module (via I2C) for persistent, accurate offline time tracking and automated drift correction via NTP.
- **OTA Auto-Rollback**: Implemented an automated firmware rollback safety mechanism that reverts to the previous stable firmware if a boot loop crash is detected after an OTA update.
- **Error Handling**: Added UI and Docker collector support for detecting and alerting on RTC hardware failures.

### v20.4.4 (16 Aug 2026)
- **Terminology Update**: Refactored sensor terminology across the codebase, replacing "Internal" with "Water" and "External" with "Ambient" for clearer temperature context.

### v20.4.3 (16 Aug 2026)
- **System Stability**: Improved watchdog timer configuration during setup and Wi-Fi connection loops to prevent unexpected system crashes.
- **Display Upgrade**: Migrated the OLED display driver to Adafruit SH110X and introduced I2C bus clearing routines for enhanced reliability.
- **WebUI Enhancements**: Upgraded dashboard graphics by replacing standard emojis with scalable SVG icons.

### v20.4.0 (09 Jul 2026)
- **Sensor Upgrades**: Upgraded the external sensor to DHT22 and integrated a humidity tracking system.
- **AP Connectivity**: Improved self-hosted AP connectivity by removing authentication requirements and disabling forced captive portal redirection.
- **OLED Display**: Improved internal OLED display by centering the data for a better visual layout.
- **Documentation**: Comprehensive updates to the main automation and RPi Collector documentation.

### v20.3.1 (07 Jul 2026)
- **Bug Fixes**: Minor UI layout fixes and API query adjustments.

### v20.3.0 (07 Jul 2026)
- **Self-Hosted AP DNS Block**: Added DNS blocking for the self-hosting Access Point to improve captive portal routing.

### v20.2.1 (07 Jul 2026)
- **OTA Safeguards**: Disabled the rollback button during active OTA uploads to prevent state inconsistencies.

### v20.2.0 (07 Jul 2026)
- **Restore Validation**: Added firmware version compatibility and missing field validation checks before restoring configurations.

### v20.1.0 (07 Jul 2026)
- **Scheduled OTA Updates**: Added support for scheduling firmware updates to install automatically at a designated time.

### v20.0 (06 Jul 2026)
- **Auto-Reboot**: Added an automated reboot scheduling system.
- **Staggered Relay Startup**: Implemented staggered relay initialization during system startup to prevent power surges.

---

## v19.x (Jul 2026)

### v19.2 (02 Jul 2026)
- Bug fixes and minor stability enhancements.

### v19.1 (01 Jul 2026)
- Stability improvements.
- General bug fixes.

### v19.0 (01 Jul 2026)
- **Dynamic IP Allowlist**: Replaced hardcoded IP lists with dynamic WebUI IP discovery for better network flexibility.

---

## v18.0 (01 Jul 2026)
- **Dynamic TimeSync System**: Moved time synchronization server to its own dynamic system for enhanced reliability.

---

## v17.0 (30 Jun 2026)
- **Wi-Fi Rewrite**: Comprehensive rework of the Wi-Fi logic for better connectivity.
- **Reset Device**: Added reset functionality from the WebUI.

---

## v16.0 (29 Jun 2026)
- **OTA Rollback**: Added manual rollback capability to the Over-The-Air update system.
- **Manual Time Synchronization**: Users can now trigger time sync manually.
- **Self-hosted AP Mode**: Added fallback Access Point mode for local setup and hosting.
- **Authentication System v2**: Upgraded the authentication mechanism for enhanced security.

---

## v15.0 (28 Jun 2026)
- **OTA Firmware Updates**: Implemented seamless Over-The-Air firmware updates.

---

## v14.x (Jun 2026)

### v14.1 (27 Jun 2026)
- **Dark Theme**: Added a modern dark theme option to the ESP32 WebUI.

### v14.0 (27 Jun 2026)
- **Feeding Mode**: Implemented (and rewritten) the feeding mode logic.

---

## v13.x (Jun 2026)

### v13.1 (26 Jun 2026)
- **WebUI Separation**: Separated HTML pages into their own distinct files for better maintainability.
- **Schedule Editor**: Added detailed logic to edit existing schedules.

### v13.0 (26 Jun 2026)
- **Error Handling Overhaul**: Comprehensive rework of error detection and logging.
- **Maintenance Mode**: Introduced maintenance mode for the Docker container.

---

## v12.0 (25 Jun 2026)
- **Docker Management**: Integrated Docker container support for external deployment.
- **Docker Controls**: Added overall system enable/disable handling from the container.

---

## v11.x (May 2026)

### v11.1 (26 May 2026)
- **Email System Redesign**: Comprehensive rework of email notifications.
- **Dashboard Improvements**: Refined the dashboard interface.

### v11.0 (25 May 2026)
- **Dashboard Interface**: Introduced a new high-level dashboard.

---

## v10.x (May 2026)

### v10.1 (25 May 2026)
- **Docker Support**: Initial Docker support integrated into the project.

### v10.0 (21 May 2026)
- **Local OLED Display**: Added support for an OLED screen to display status and temperature locally.

---

## v9.0 (26 Jul 2025)
- **External Sensor Framework**: Initial setup to support various external sensors in the aquarium.

---

## v8.x (Jul 2025)

### v8.1 (12 Jul 2025)
- **HTML/WebUI Rewrite**: Completely redid all HTML pages for better structure and UI.

### v8.0 (12 Jul 2025)
- **Temporary Schedules**: Logic implemented for running one-off/temporary schedules.

---

## v7.0 (14 Jun 2025)
- **ESP32 Internal RTC**: Migrated timekeeping to use the ESP32's Internal Real-Time Clock for far better time reliability.

---

## v6.x (Feb - Mar 2025)

### v6.1 (14 Mar 2025)
- **Temperature Sensor**: Implemented temperature sensor reading logic.

### v6.0 (24 Feb 2025)
- **Email Notifications**: System added to email logs and critical alerts.

---

## v5.x (Jan 2025)

### v5.2 (07 Jan 2025)
- **Automatic Logging**: System logs data periodically (every 90 mins).
- **Timestamp Improvements**: Formatted timestamps introduced into logs.

### v5.1 (05 Jan 2025)
- **Persistent Log Storage**: Storing logs persistently across reboots.
- **Log Viewer**: Added a dedicated UI to view historical logs.
- **Log Limits**: Implemented maximum log limit handling.

### v5.0 (04 Jan 2025)
- **Day-based Schedules**: Schedule structure upgraded to support active days.
- **Initial OTA**: First implementation logic for Over-The-Air updates (later refined).

---

## v4.x (Dec 2024 - Jan 2025)

### v4.1 (01 Jan 2025)
- **Calendar Support**: Base date and calendar-level scheduling added.

### v4.0 (31 Dec 2024)
- **Logging System**: Added on-page webpage logger.
- **Watchdog**: System watchdog implementation for stability.
- **Password Authentication**: Basic password logic added.
- **Schedule Conflict Detection**: Prevents adding overlapping schedules.
- **Major WebUI Improvements**: Refined UI interactions, warnings for empty fields, success dialogues.

---

## v3.0 (30 Dec 2024)
- **Physical Override**: Switch integration for physical override control.
- **Fail-safe Operation**: System won't break if server time sync is unavailable.
- **Physical Error Indication**: LED triggers to indicate system errors.

---

## v2.0 (29 Dec 2024)
- **Persistent Scheduling**: Storing schedules into permanent memory.
- **Desktop ↔ ESP32 Sync**: Synchronized interactions between ESP32 and Desktop app.
- **WebUI State Sync**: Active sessions now change states and display current relay states in real-time.

---

## v1.0 (28 Dec 2024)
- **Initial Working Controller**: Base logic for the ESP32 Aquarium Controller.
- **Desktop Application**: Created base for the desktop Python app.
- **Basic Timekeeping**: Added foundational time tracking to the codebase.
