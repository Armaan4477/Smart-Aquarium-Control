# ESP32 Aquarium Controller

![Platform](https://img.shields.io/badge/platform-ESP32-green.svg)
![Framework](https://img.shields.io/badge/framework-Arduino-orange.svg)

This directory contains the firmware for the ESP32-based hardware controller. It handles real-time equipment scheduling, temperature monitoring, manual overrides and serves a robust local web interface.

## Key Features

- **Responsive Web Dashboard**: Manage your aquarium from any device with WebSocket-powered near real-time updates for relay states and sensor data. Fully optimized for offline loading with no external dependencies, features dynamic main-page pop-ups for critical system alerts and errors, auto-hides the disabled sensor card when only one DS18B20 sensor is active, marks unsaved setting edits with yellow pending indicators, and includes a **Persistent Dark Mode** (with AMOLED pure-black styling on mobile) saved directly to EEPROM.
- **Feeding Mode**: A dedicated one-click pause for the wave maker and air pump with a configurable duration (`1–30` minutes, default `5` minutes, stored in `FeedingConfig` in EEPROM and adjusted via **Feeding Control** `/feedingctrl`), complete with a live countdown timer on the dashboard.
- **Advanced Scheduling System**:
  - **Main Schedules (`/mainSchedules`)**: Unified schedule management with collapsible sub-sections for **Light & Air Pump** recurring day-of-week ON/OFF schedules (with automatic conflict detection) and **Wavemaker Settings** (periodic interval cycling for `Relay 1` across a daily Start/End window supporting overnight wrap, precomputing up to `240` cycles into EEPROM on Save). Both equipment schedules and generated WaveMaker intervals are shown together in the same **Configured Schedules** list (with filter pills; generated WaveMaker rows link directly to Wavemaker Settings instead of individual Activate/Edit/Delete buttons, while leftover legacy Relay 1 entries remain deletable).
  - **Temporary Schedules (`/tempschedules`)**: One-time, auto-expiring schedules (up to 2 per relay across WaveMaker, Light, and Air Pump) for ad-hoc equipment control.
- **Precision Temperature Monitoring**:
  - Dual DS18B20 temperature sensors (Water temperature and Ambient temperature).
  - Per-sensor enable/disable toggles and software-based calibration offsets saved to EEPROM.
- **4-Channel Relay Control**:
  - **Relay 1**: Wave Maker
  - **Relay 2**: Main Light (supports startup color-cycle sequences)
  - **Relay 3**: Air Pump
  - **Relay 4**: Secondary Light Control (synchronized with Relay 2)
- **Local OLED Display**: 128x64 I2C OLED screen for at-a-glance status monitoring. Features customizable display schedules, power override modes (`Follow Schedule`, `Force ON`, `Force OFF`), sensor layout overrides (`Dynamic`, `Force Water`, `Force Ambient`, `Force Both` — with Dynamic auto-expanding to full screen when only one sensor is enabled), adjustable contrast/brightness (`10%–100%` in 10% steps), dedicated `"OTA UPDATE / IN PROGRESS..."` screen, dynamic error state visualization (blinking `E`/`ERR` for active errors, `--` for acknowledged errors), and pixel-diffed I2C updates (comparing formatted 1-decimal output and active layout so idle reads, OFF states, contrast-only changes, and active OTA updates avoid redundant I2C frames).
- **Physical Manual Overrides with Absolute Priority**: Hardware switches to immediately bypass automation regardless of software schedules or active Feeding Mode:
  - **Switch 1**: Overrides Wave Maker (Relay 1) & Air Pump (Relay 3)
  - **Switch 2**: Overrides Main Light (Relay 2 & 4)
- **High-Efficiency In-Memory Logging**: Thread-safe static in-memory circular ring buffer delivers microsecond log streaming to HTTP clients with zero heap fragmentation, periodically syncing to LittleFS without repetitive flash parsing.
- **Automated Alerts**: Automated email notifications for system startups, periodic status checks and sensor errors (Email functionality is disabled by default to prevent startup errors until safely configured via the UI), paired with NeoPixel status LED and WebUI pop-ups.
- **Modular Web Interface**: Web pages are compartmentalized into separate header files (`page_*.h`) for clean code organization and maintainability.
- **Robust Timekeeping**: Hardware-backed time tracking using a DS1307 external RTC (Real-Time Clock) ensures time persists across power losses, paired with automatic daily NTP synchronization and drift correction.
- **Zero-Heap HTTP Server, Telemetry & Concurrency**: Runs on ESP-IDF's `esp_http_server` (ports 80 and 82) with streaming `httpd_req_recv()` for `/api/restore` and `/update`, a custom zero-heap `StaticJsonAllocator` with `#define ARDUINOJSON_POOL_CAPACITY 16` for ArduinoJson 7, static FreeRTOS tasks (`xTaskCreateStaticPinnedToCore`) and mutexes (`xSemaphoreCreateMutexStatic`), and fixed stack/static `snprintf` buffers—eliminating `String` and `JsonDocument` heap fragmentation. Non-blocking state machines for light color strobing and DS18B20 OneWire temperature polling eliminate Watchdog Timer (WDT) triggers and CPU freezes, and hardware brownout reset is re-enabled after setup for clean EMI/power-glitch recovery.
- **Dynamic Port 80 Lifecycle**: Port 82 (`apiHttpServer`, `max_uri_handlers = 80`) hosts the full JSON/control/OTA API for the Docker collector, while `/api/status` exposes live relay, feeding, raw/calibrated sensor, OLED display power/mode/brightness, temporary schedule version, OTA pending mode, and log ID fields. On boot (when Wi-Fi is connected, AP mode is off, and Docker integration is enabled), the ESP32 waits up to 90s (3× 30s pings) for Docker before starting Port 80 (`max_uri_handlers = 96`), and stops Port 80 + WebSockets whenever Docker is connected to free heap/stack memory—automatically starting Port 80 if AP mode is active, 3 pings are missed, or when triggered via `POST /api/webui/override`.

---

## Hardware Requirements

- **Microcontroller**: ESP32 Development Board
- **Relays**: 4-Channel Relay Module (5V/3.3V compatible)
- **Sensors**: 2x DS18B20 Temperature Sensors (1x Waterproof recommended for water temperature, 1x for ambient temperature), and 1x DS1307 RTC Module (I2C)
- **Display**: 128x64 I2C OLED Display (SH1106)
- **Inputs/Outputs**: 
  - 2x Physical Switches (for manual overrides)
  - 1x Status/Error LED (with appropriate current-limiting resistor)
- **Power**: Adequate power supply for the ESP32 and relay board
- **Target Equipment**: Wave Maker, Aquarium Lights, Air Pump

---

## Wiring Diagram

| Component | Pin | Notes |
| :--- | :--- | :--- |
| **Relay 1 (Wave Maker)** | `GPIO 18` | |
| **Relay 2 (Light)** | `GPIO 19` | |
| **Relay 3 (Air Pump)** | `GPIO 23` | |
| **Relay 4 (Secondary Light)**| `GPIO 25` | |
| **Switch 1 (Override 1)** | `GPIO 33` | Connect to GND via switch |
| **Switch 2 (Override 2)** | `GPIO 32` | Connect to GND via switch |
| **Status / Error LED** | `GPIO 4` | NeoPixel WS2812B RGB Data |
| **Water Temp Sensor** | `GPIO 26` | Requires 4.7kΩ pull-up resistor |
| **Ambient Temp Sensor** | `GPIO 27` | DS18B20 ambient temp (requires 4.7kΩ pull-up resistor) |
| **I2C SDA** | `GPIO 21` | I2C Data (Shared by OLED and DS1307 RTC) |
| **I2C SCL** | `GPIO 22` | I2C Clock (Shared by OLED and DS1307 RTC) |

---

## Installation & Setup

1. **Clone the Repository**:
   ```bash
   git clone https://github.com/yourusername/Smart-Aquarium-Control.git
   ```
2. **Open the Project**: Load this `automation` folder in the Arduino IDE or PlatformIO.
3. **Install Dependencies**: Ensure the following libraries are installed:
   - `WiFi`, `esp_http_server` (built into ESP32 Arduino core), `DNSServer`, `WebSocketsServer`, `WiFiUDP`
   - `ArduinoJson`, `EEPROM`, `LittleFS`, `WiFiClientSecure`
   - `ReadyMail` (for SMTP emails)
   - `OneWire`, `DallasTemperature`
   - `TimeLib`, `Ticker`, `RTClib` (for DS1307 RTC)
   - `Adafruit GFX Library`, `Adafruit SH110X` (for OLED)
   - `Update` (for OTA updates)
4. **Review Deployment Settings**: 
   - Update the `allowedIPs` list in the Web UI (Device Settings) to match your local network devices if needed.
   - Use the **Sensor Control** page (`/tempcontrol`) after flashing to enable/disable individual DS18B20 sensors or adjust calibration offsets.
5. **Configure Board & Upload**: 
   - Board: `ESP32 Dev Module` (or your specific ESP32 board).
   - **Partition Scheme**: Select **`Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)`** (`min_spiffs`) to ensure adequate space for dual-partition OTA updates and rollbacks.
   - Flash the code to your ESP32.
6. **Initial Setup (Wi-Fi Provisioning & Guided Wizard)**: Connect your device to the ESP32's fallback access point (`ESP32_Aquarium` / `aquarium123`). Navigate to `http://192.168.4.1` in your browser to open `/setup`, where you can **Follow Guided Setup** (5-step wizard for Wi-Fi, Device Access, Schedules, Sensors, and Email while keeping the AP active), jump to **Wi-Fi Config**, **Backup & Restore**, or **Go to Dashboard** (`/?dashboard=1`).
7. **Complete Setup**: On finishing the wizard, the prompt displays the connected home Wi-Fi IP and reboots the ESP32 in the background when you click **Go to IP Address** or **Close**.
8. **Access**: Once connected to your local network, navigate to the ESP32's assigned IP address in your web browser.

---

## Usage Guide

### Web Interface
The intuitive web dashboard provides complete control over your aquarium (including a built-in Dark Mode toggle). Navigate through dedicated pages to:
- **Initial Setup (`/setup`)**: Landing page shown when no home Wi-Fi credentials are stored, offering a 5-step Guided Setup wizard, direct links to Wi-Fi Config and Backup & Restore, or a Dashboard bypass (`/?dashboard=1`).
- **Dashboard**: View live sensor readings and manually toggle equipment. Relay buttons automatically turn **yellow** to clearly indicate when a physical or manual override is active. Also features a **Feeding Mode** button displaying the configured duration (`Feeding Mode (Xm)`) and a live countdown when active.
- **Device Settings**: A central hub to manage system configuration, hardware setup (**Sensor Control**, **Display Control**, **Feeding Control**), security, and maintenance, including syncing time, scheduled auto-reboots, and factory resets.
- **Schedules (`/mainSchedules`)**: Unified page with collapsible sub-sections for **Light & Air Pump** recurring weekly schedules and **Wavemaker Settings** (periodic ON/OFF interval cycling inside a daily Start/End window with yellow unsaved-change indicators and live cycle preview), plus a combined **Configured Schedules** list showing all schedules together.
- **Feeding Control (`/feedingctrl`)**: Configure Feeding Mode duration (`1–30` minutes) using a 4-stop preset slider (`5m`, `10m`, `15m`, `30m`) or a custom minute textbox, with yellow unsaved-change indicators and EEPROM persistence.
- **Temp Schedules (`/tempschedules`)**: Set up one-time, expiring temporary schedules across all relays.
- **Sensor Control (`/tempcontrol`)**: Monitor raw temperature data, enable/disable individual sensors, and calibrate water/ambient sensors.
- **WiFi Config**: Manage Wi-Fi credentials and connection settings directly from the web interface. Features network scanning and dynamic AP fallback management.
- **Auth Config**: Update Web UI login credentials (default is `Admin` / `Admin`, saved persistently to EEPROM).
- **Email Config**: Manage SMTP email credentials directly from the web interface (saved persistently to EEPROM).
- **NTP Config**: Configure custom time synchronization (NTP) servers and test connectivity directly from the web interface.
- **Docker Config**: Enable/disable the ESP32's port 82 collector API (with a warning when disabling from the Docker WebUI, as Port 80 will automatically start for direct ESP32 recovery).
- **Auto Reboot Config**: Configure scheduled automatic system reboots to maintain long-term stability.
- **Display Control (`/displayctrl`)**: Configure OLED screen operating hours, Display Power Override (`Follow Schedule` / `Force ON` / `Force OFF`), Sensor Display Override (`Dynamic` / `Force Water` / `Force Ambient` / `Force Both`), and Display Brightness (`10%–100%` slider).
- **System Logs (`/logs`)**: Review historical events, errors and system warnings.
- **Backup & Restore (`/backuprestore`)**: Download `aquarium_backup.json` containing all persistent EEPROM config blocks (including `wavemakerConfig` and `feedingConfig`), or upload either `aquarium_backup.json` or Docker's `aquarium_complete_backup.json` (Docker-specific sections are safely skipped with version and missing/ignored-field compatibility notices before auto-reboot).
- **OTA Updates (`/ota`)**: Securely perform Over-The-Air (OTA) firmware updates directly from the dashboard without needing physical access to the ESP32. Supports **Update Now**, **Update When No Schedule Active** (waits until no Main Schedule, Wavemaker ON cycle, Temporary Schedule, or Feeding Mode is active, or applies immediately if idle—ignoring the OLED Display Schedule and physical switches), and **Schedule for Midnight**, alongside a dedicated `"OTA UPDATE / IN PROGRESS..."` OLED screen, **Scheduled Update Cancellation** (`POST /api/ota_cancel`), and an **Automatic Rollback Safety Mechanism** that detects boot loop crashes and safely reverts to the previous stable firmware.

### Physical Manual Overrides
Physical switches allow you to instantly override automated schedules without accessing the web interface:
- **Switch 1**: Force-enables the Wave Maker & Air Pump (Relays 1 & 3).
- **Switch 2**: Force-enables the Main Light (Relay 2 & 4).

**Note**: These switches function as temporary overrides. Releasing the switch immediately returns control to the scheduling engine.

### Monitoring and Alerts
- **Startup Sequence**: Reconciles current time with schedules upon successful NTP sync.
- **Sensor Polling**: Water temps update every 20s, ambient every 60s.
- **Health Checks**: Schedule verification runs every second.
- **Email Reporting**: Automated status emails are dispatched periodically and upon critical sensor failures.
- **Fallback Access Point**: If WiFi fails to connect, the ESP32 hosts a fallback AP (`ESP32_Aquarium` / `aquarium123`). This mode provides full Web UI access and allows for safe OTA updates even when the local network is down. When connected to this AP, the Web UI automatically bypasses login authentication for seamless access.
