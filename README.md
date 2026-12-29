# Smart Aquarium Control System

![License](https://img.shields.io/badge/license-MIT-blue.svg)

A comprehensive, dual-component aquarium automation and monitoring system. This project ensures your aquatic ecosystem remains stable by providing real-time equipment control, scheduled automation, localized alerting mechanisms and long-term historical data collection.

## Project Structure

This repository is split into two primary components:

1. **[ESP32 Controller (`/automation`)](./automation/README.md)**
   The core hardware controller built on the ESP32 platform. It handles all real-time sensor monitoring (water temperature and ambient temperature), equipment scheduling (wave makers, lights, air pumps), physical overrides and serves the local web-based control dashboard.

2. **[Raspberry Pi Collector (`/rpi-collector`)](./rpi-collector/README.md)**
   A complementary data logging service running on a Raspberry Pi via Docker. It routinely polls the ESP32 for sensor readings and system states, stores them in a local SQLite database and provides a RESTful API for historical data querying.

## Key System Features

- **Automated Equipment Scheduling:** Manage lights and air pumps through weekly recurring schedules and manage the **WaveMaker** through periodic interval cycles (up to 240 precomputed ON/OFF slots persisted in EEPROM) inside one unified **Main Schedules** page (`/mainSchedules`) with collapsible configuration sub-sections and a merged schedule list, plus temporary one-time schedules across all relays. Includes a dedicated one-click **Feeding Mode** with configurable duration (`1–30` minutes via **Feeding Control** `/feedingctrl`) to temporarily pause water circulation.
- **Maintenance Mode:** Temporarily pause automated background polling and email alerts via the data collector to safely perform tank maintenance without triggering false alarms.
- **Configuration & Firmware Management:** Cross-compatible Backup/Restore (`aquarium_backup.json` on ESP32 and `aquarium_complete_backup.json` with Docker auth/allowlist/SMTP configs on Docker, covering main schedules, Wavemaker intervals, Feeding Control, and all system configs with compatibility checks, Docker blank/default reset on ESP32-only uploads, and auto-reboot), custom NTP time synchronization paired with a robust DS1307 hardware RTC for persistent timekeeping, flexible Over-The-Air (OTA) firmware updates (**Update Now**, **Update When No Schedule Active**, or **Schedule for Midnight**, plus on-demand GHCR online updates on Docker) with cancellation support (`/api/ota_cancel`), OLED `"OTA UPDATE / IN PROGRESS..."` screen, and automatic rollback safety on boot failures.
- **Wi-Fi Provisioning & Guided Setup System:** Built-in fallback Access Point (AP) mode for initial network setup and recovery. When no home Wi-Fi credentials are stored, `GET /` routes to `/setup`—offering **Follow Guided Setup** (a 5-step wizard covering Wi-Fi, Device Access, Schedules, Sensors, and Email with AP kept active until completion), **Wi-Fi Config**, **Backup & Restore**, or **Go to Dashboard** (`/?dashboard=1`).
- **Persistent Dark Mode:** A modern, customizable Web UI with a built-in dark mode that remembers your preference.
- **Precision Environmental Monitoring:** Dual DS18B20 sensor setup for tracking water and ambient temperatures, with per-sensor enable/disable controls, software calibration offsets, and auto-adjusting single-sensor dashboard cards (hiding the disabled sensor and scaling text cleanly).
- **Robust Hardware Controls:** Local OLED status display with scheduled power control, Display Power Override (`Follow Schedule`, `Force ON`, `Force OFF`), Sensor Display Override (`Dynamic`, `Force Water`, `Force Ambient`, `Force Both`), adjustable brightness (`10%–100%`), pixel-diffed I2C writes, and physical override switches for immediate, web-free access.
- **Historical Data Logging:** Automated data collection every 60 seconds, stored in an SQLite database for trend analysis.
- **Reliable Alerting & Multi-Tier Email Notifications:** Features dynamic WebUI pop-ups and NeoPixel hardware status indications, paired with a multi-tiered email notification system supporting four selectable modes (**All Emails**, **Alerts Only** for critical errors and offline events, **Custom** for individual category control, or **Completely Off**), with on-demand SMTP delivery verification and automatic offline email queuing with background retry.
- **Production-Grade Embedded Stability:** Uses ESP-IDF's `esp_http_server` with streaming `httpd_req_recv()` for `/api/restore` and `/update`, a custom zero-heap `StaticJsonAllocator` (with `ARDUINOJSON_POOL_CAPACITY 16`) for ArduinoJson 7, static FreeRTOS tasks and mutexes, zero-heap telemetry streaming, thread-safe FreeRTOS multi-core synchronization (`stateMutex`, `i2cMutex`), brownout protection after RF init, non-blocking hardware state machines, and an in-memory static ring buffer that eliminates flash wear and watchdog resets.
- **Dedicated Docker Port 82 API & Dynamic Port 80 Lifecycle:** All ESP32 controls, schedules, wavemaker settings, display, calibration, backup/restore, and OTA endpoints are exposed on port 82 for the Docker collector. While Docker is actively pinging (30s interval, 3× missed-ping / 90s timeout), the ESP32 automatically stops its port 80 WebUI + WebSockets to save RAM, and starts them immediately if AP mode is active, Docker disconnects, or a timed Port 80 override is triggered.
- **Multi-Page Docker WebUI, DB-Backed Connection & Live Cache:** The Docker container serves a matching 100%-offline multi-page WebUI (with Device Settings subpages including `/feedingctrl`, a first-run ESP32 IP/credential setup prompt stored in SQLite and editable in Docker Settings, on-demand ESP32 writes, automatic live-state UI updates via `collector.py`'s 5-second local cache with zero continuous browser-to-ESP32 polling, real-time local uptime & header RTC clock, AMOLED mobile dark mode, yellow unsaved-change indicators, unified ESP32/Docker email sender selection, and local SQLite-backed Basic Auth + auto-saving IP Allowlist) with zero external CDNs or cloud assets.
- **Local Network Independence:** Fully offline-optimized, self-hosted web interface that operates entirely over your LAN without reliance on external cloud services or CDNs.

## Getting Started

Please refer to the specific component documentation for installation and setup instructions:

- **Hardware & ESP32 Setup:** See the [ESP32 Controller Documentation](./automation/README.md)
- **Data Collector Setup:** See the [Raspberry Pi Collector Documentation](./rpi-collector/README.md)

---

## License

This project is open-source and available under the [MIT License](LICENSE).