# Repository Agent Guidelines (`Smart-Aquarium-Control`)

Follow these architectural rules whenever designing, modifying, or adding features to this repository.

## 1. ESP32 Is the Source of Truth
- **Core state lives on the ESP32 (`automation/`):** Equipment schedules (main & temporary), relay/override states, sensor calibration, display settings, and automation logic are owned and persisted by the ESP32 (EEPROM / LittleFS / RTC).
- **Docker (`rpi-collector/`) is a companion service:** The Docker collector aggregates telemetry, stores long-term SQLite history, sends optional collector-side SMTP alerts, and provides an enhanced WebUI—it must never replace the ESP32 as the source of truth for device state.

## 2. Standalone ESP32 Operation (Zero Docker Dependency)
- **Full offline/autonomous execution:** The ESP32 must always function completely independently if the Docker container is stopped, unreachable, or not deployed (including automatically serving its Port 80 WebUI + Port 81 WebSockets whenever Docker is offline or AP mode is active).
- **No mandatory Docker hooks for device features:** Any new aquarium control, scheduling, sensor, display, or firmware feature must execute natively on the ESP32 without requiring the Docker container—unless the user explicitly specifies a Docker-assisted design or the feature is inherently Docker-only (e.g., SQLite historical charts, collector-side SMTP reporting, Docker-local auth/IP allowlist, or maintenance mode).

## 3. Dual-Dashboard Parity for Shared Features
- **Update both UIs together:** Whenever a new feature or setting is common to both the ESP32 and Docker, implement it across **both** interfaces in the same change:
  - **ESP32 (`automation/`):** Backend handler registered on both Port 80 (`httpServer`) and Port 82 (`apiHttpServer`, bumping `max_uri_handlers` if needed) + ESP32 WebUI page (`automation/page_*.h`).
  - **Docker (`rpi-collector/`):** On-demand forwarding endpoint in `rpi-collector/api.py` targeting `ESP32_IP:82` + matching UI in `rpi-collector/static/*.html`.
- Keep page structure, categories, and theme consistent across both WebUIs.

## 4. Network, Polling & Memory Constraints
- **100% LAN / Intranet self-contained:** Never introduce external CDNs, cloud fonts, or internet-only runtime assets in either WebUI.
- **On-demand Docker WebUI requests:** Do not add continuous browser-to-ESP32 polling loops in `rpi-collector/static/`; fetch ESP32 endpoints only on page load, user action, or manual refresh. Background polling belongs strictly in `rpi-collector/collector.py`.
- **ESP32 memory safety:** Keep `automation/automation.ino` zero-heap in hot paths (`StaticJsonAllocator` with `ARDUINOJSON_POOL_CAPACITY 16`, fixed buffers, non-blocking state machines, static FreeRTOS tasks/mutexes).
