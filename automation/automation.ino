#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <WebSocketsServer.h>
#include <WiFiUdp.h>
#include <vector>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <string>
#include <Ticker.h>
#include <esp_task_wdt.h>
#include <TimeLib.h>
#include <RTClib.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#define ENABLE_SMTP
#include <ReadyMail.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>
#include <time.h>
#include <Wire.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <Adafruit_NeoPixel.h>
#include <Update.h>
#include <rom/rtc.h>

#define FIRMWARE_VERSION "V20.6.0"
#define FIRMWARE_DATE "16/11/2026"

#include "page_main.h"
#include "page_email_config.h"
#include "page_docker_config.h"
#include "page_display_ctrl.h"
#include "page_logs.h"
#include "page_temp_ctrl.h"
#include "page_temp_schedules.h"
#include "page_main_schedules.h"
#include "page_backup_restore.h"
#include "page_ota.h"
#include "page_device_settings.h"
#include "page_auth_config.h"
#include "page_wifi_config.h"
#include "page_ntp_config.h"
#include "page_auto_reboot.h"
#include "favicon.h"

// --- RTC Crash Protection ---
RTC_DATA_ATTR int bootCrashCount = 0;
RTC_DATA_ATTR uint32_t bootCrashMagic = 0;

// --- Hardware Pin Definitions ---
const int relay1 = 18;       // Wave Maker
const int relay2 = 19;       // Main Light
const int relay3 = 23;       // Air Pump
const int relay4 = 25;       // Secondary Light Control
const int switch1Pin = 33;   // Physical Switch 1
const int switch2Pin = 32;   // Physical Switch 2
const int errorLEDPin = 4;   // Status / Error NeoPixel
#define ONE_WIRE_BUS 26      // DS18B20 Water Temperature
#define EXTERNAL_DHT_PIN 27  // DHT22 Ambient Temperature / Humidity
#define EXTERNAL_DHT_TYPE DHT22
#define OLED_SDA 21  // I2C SDA (OLED & DS1307)
#define OLED_SCL 22  // I2C SCL (OLED & DS1307)
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

// --- Error Bitmasks ---
const uint16_t ERR_WIFI = 1 << 0;
const uint16_t ERR_NTP = 1 << 1;
const uint16_t ERR_TEMP_INT = 1 << 2;
const uint16_t ERR_TEMP_EXT = 1 << 3;
const uint16_t ERR_RTC = 1 << 4;

// --- Time Constants ---
const long gmtOffset_sec = 19800;  // IST (+5:30)
const int daylightOffset_sec = 0;
const char* fallbackNtpServer = "pool.ntp.org";

// --- FreeRTOS Mutexes & Handles ---
SemaphoreHandle_t stateMutex = NULL;     // Guards all shared state variables
SemaphoreHandle_t i2cMutex = NULL;       // Guards Wire (OLED + DS1307 RTC)
SemaphoreHandle_t sensorMutex = NULL;    // Guards 1-Wire & DHT sensor reads
SemaphoreHandle_t logMutex = NULL;       // Guards static log ring buffer
SemaphoreHandle_t littleFsMutex = NULL;  // Guards LittleFS file operations

TaskHandle_t networkTask = NULL;
TaskHandle_t controlTask = NULL;

// --- Forward Declarations ---
void updateOLED(bool forceRedraw = false);
void setNeoPixelColor(uint8_t r, uint8_t g, uint8_t b);
void overrideLEDState();
void broadcastRelayStates();
void requestWsBroadcast();
void storeLogEntry(const char* msg);
void storeLogEntry(const String& msg);
bool getRTCTime(struct tm* tm_info);
void attemptTimeSync();
void syncRelayHardware();
void activateRelay(int relayNum, bool manual);
void deactivateRelay(int relayNum, bool manual);
void checkSchedules();
void checkScheduleslaunch();
void checkTemporarySchedules();
void checkoverride1();
void checkoverride2();
void sendEmailWithLogs(const char* trigger);
bool checkAuthentication();

// --- Hardware & Driver Objects ---
Adafruit_SH1106G display = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
RTC_DS1307 rtc;
Adafruit_NeoPixel errorLED(1, errorLEDPin, NEO_GRB + NEO_KHZ800);
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
DHT externalSensors(EXTERNAL_DHT_PIN, EXTERNAL_DHT_TYPE);
const byte DNS_PORT = 53;
DNSServer dnsServer;
WebServer server(80);
WebServer apiServer(82);
WebSocketsServer webSocket = WebSocketsServer(81);
WiFiClientSecure ssl_client;
SMTPClient smtp(ssl_client);

// --- Data Structures ---
struct Schedule {
  int id;
  int relayNumber;
  int onHour;
  int onMinute;
  int offHour;
  int offMinute;
  bool enabled;
  bool daysOfWeek[7];
};

struct TemporarySchedule {
  int id;
  int relayNumber;
  int onHour;
  int onMinute;
  int offHour;
  int offMinute;
  bool hasOnTime;
  bool hasOffTime;
  bool enabled;
  bool onFired;
  bool offFired;
};

struct CalibrationData {
  float internalOffset;
  float externalOffset;
  float externalHumidityOffset;
};

struct DisplaySchedule {
  uint8_t magic;
  int onHour;
  int onMinute;
  int offHour;
  int offMinute;
  uint8_t overrideMode;  // 0=schedule, 1=always on, 2=always off
  bool enabled;
};

struct EmailConfig {
  uint8_t magic;
  bool enabled;
  char senderAccount[64];
  char senderPassword[64];
  char recipient[64];
};

struct DockerConfig {
  uint8_t magic;
  bool enabled;
};

struct ThemeConfig {
  uint8_t magic;
  bool isDarkMode;
};

struct AuthConfig {
  uint8_t magic;
  char username[32];
  char password[32];
};

struct WifiConfig {
  uint8_t magic;
  char ssid[32];
  char password[64];
  char apSsid[32];
  char apPassword[64];
};

struct NtpConfig {
  uint8_t magic;
  char server[64];
};

struct AutoRebootConfig {
  uint8_t magic;
  bool enabled;
  uint8_t hour;
  uint8_t minute;
  bool days[7];
};

struct AllowedIP {
  char ip[16];
  char note[16];
};

// --- In-Memory Zero-Heap Log Ring Buffer ---
#define MAX_LOG_ENTRIES 18
#define MAX_LOG_MSG_LEN 96
struct StaticLogEntry {
  uint32_t id;
  char timestamp[24];
  char message[MAX_LOG_MSG_LEN];
};

static StaticLogEntry logRingBuffer[MAX_LOG_ENTRIES];
static size_t logCount = 0;
static size_t logHead = 0;
static uint32_t logIdCounter = 0;
static volatile bool logsDirty = false;

// --- EEPROM Memory Map (Exact 100% Backward Compatibility) ---
const int EEPROM_SIZE = 4096;
const int MAX_SCHEDULES = 10;
const int SCHEDULE_SIZE = sizeof(Schedule);
const int SCHEDULE_START_ADDR = 0;
const int CALIBRATION_START_ADDR = SCHEDULE_START_ADDR + (MAX_SCHEDULES * SCHEDULE_SIZE) + 1;
const int CALIBRATION_SIZE = sizeof(CalibrationData);
const int DISPLAY_SCHEDULE_ADDR = CALIBRATION_START_ADDR + CALIBRATION_SIZE + 1;
const int EMAIL_CONFIG_ADDR = DISPLAY_SCHEDULE_ADDR + sizeof(DisplaySchedule) + 1;
const int DOCKER_CONFIG_ADDR = EMAIL_CONFIG_ADDR + sizeof(EmailConfig) + 1;
const int THEME_CONFIG_ADDR = DOCKER_CONFIG_ADDR + sizeof(DockerConfig) + 1;
const int AUTH_CONFIG_ADDR = THEME_CONFIG_ADDR + sizeof(ThemeConfig) + 1;
const int WIFI_CONFIG_ADDR = AUTH_CONFIG_ADDR + sizeof(AuthConfig) + 1;
const int NTP_CONFIG_ADDR = WIFI_CONFIG_ADDR + sizeof(WifiConfig) + 1;
const int IP_ALLOWLIST_ADDR = NTP_CONFIG_ADDR + sizeof(NtpConfig) + 1;
const int MAX_ALLOWED_IPS = 20;
const int AUTO_REBOOT_CONFIG_ADDR = IP_ALLOWLIST_ADDR + 1 + (MAX_ALLOWED_IPS * sizeof(AllowedIP));

// --- Global Config Instances ---
WifiConfig wifiConfig;
NtpConfig ntpConfig;
AutoRebootConfig autoRebootConfig;
CalibrationData sensorCalibration = { 0.0f, 0.0f, 0.0f };
DisplaySchedule displaySchedule = { 0xDA, 8, 0, 22, 0, 0, true };
EmailConfig emailConfig = { 0xE2, false, "", "", "" };
DockerConfig dockerConfig = { 0xD1, false };
ThemeConfig themeConfig = { 0xDC, false };
AuthConfig authConfig = { 0xA1, "Admin", "Admin" };
std::vector<Schedule> schedules;
std::vector<TemporarySchedule> temporarySchedules;
std::vector<AllowedIP> allowedIPs;
int tempScheduleIdCounter = 0;

// --- Fallback Credentials ---
const char* fallbackApSsid = "ESP32_Aquarium";
const char* fallbackApPassword = "aquarium123";
#define SMTP_HOST "smtp.gmail.com"
#define SMTP_PORT 465
const char* emailSubject = "Aquarium Control Logs";

// --- System State Encapsulation ---
struct SystemState {
  bool relay1State = false;
  bool relay2State = false;
  bool relay3State = false;
  bool relay4State = false;
  bool overrideRelay1 = false;
  bool overrideRelay2 = false;
  float waterTemp = 0.0f;
  float externalTemp = 0.0f;
  float externalHumidity = 0.0f;
  float internalRaw = 0.0f;
  float externalRaw = 0.0f;
  float externalHumRaw = 0.0f;
  uint16_t activeErrors = 0;
  uint16_t acknowledgedErrors = 0;
  bool validTimeSync = false;
  bool validDateSync = false;
  bool feedingModeActive = false;
  unsigned long feedingModeEndTime = 0;
  bool oledPhysicalState = false;
  bool oledBlinkState = false;
  bool rtcAvailable = false;
  bool spiffsInitialized = false;
  bool isApActive = false;
  bool pendingScheduledUpdate = false;
};
static SystemState sysState;

// --- Non-Blocking Light Strobe State Machine (Relay 2) ---
const int TOGGLE_DELAY = 500;
const int TOGGLE_COUNT = 3;
struct LightStrobe {
  bool active = false;
  int step = 0;  // 0 to 5
  unsigned long nextStepTime = 0;
};
static LightStrobe lightStrobe;

// --- State Machine & Interval Constants ---
static volatile bool wsBroadcastPending = false;
static volatile bool oledUpdatePending = false;
static volatile bool emailInProgress = false;
static int lastRebootCheckDay = -1;
static unsigned long last90MinCheck = 0;
const unsigned long CHECK_90MIN_INTERVAL = 5400;  // 90 min in seconds
static bool hasLaunchedSchedules = false;
static bool startupemail = false;
static bool pointemail = false;

// Debouncing
const unsigned long HOLD_DURATION = 1500;
static unsigned long switch1PressStartTime = 0;
static unsigned long switch2PressStartTime = 0;
static bool switch1LastState = false;
static bool switch2LastState = false;

// Sensor reading state
enum Ds18b20State { DS_IDLE,
                    DS_WAITING };
static Ds18b20State dsState = DS_IDLE;
static unsigned long dsRequestTime = 0;
static unsigned long lastTempPoll = 0;
static unsigned long lastExternalTempPoll = 0;
const int MAX_TEMP_FAILURES = 5;
const int MAX_EXTERNAL_TEMP_FAILURES = 3;
static int consecutiveTempFailures = 0;
static int consecutiveExternalTempFailures = 0;

// Reconnection intervals
static unsigned long lastWifiConnectAttempt = 0;
const unsigned long WIFI_RECONNECT_INTERVAL = 30000;
static unsigned long lastNtpRetry = 0;
const unsigned long NTP_RETRY_INTERVAL = 30000;
static unsigned long apShutdownTime = 0;
static bool pendingApShutdown = false;

// --- Watchdog Helper ---
inline void resetWatchdog() {
  esp_task_wdt_reset();
}

// --- Thread-Safe Event Broadcast Request ---
void requestWsBroadcast() {
  wsBroadcastPending = true;
}

void requestOledUpdate() {
  oledUpdatePending = true;
}

// --- NeoPixel Control ---
void setNeoPixelColor(uint8_t r, uint8_t g, uint8_t b) {
  errorLED.setPixelColor(0, errorLED.Color(r, g, b));
  errorLED.show();
}

void overrideLEDState() {
  uint16_t errors;
  bool ov1, ov2;

  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    errors = sysState.activeErrors;
    ov1 = sysState.overrideRelay1;
    ov2 = sysState.overrideRelay2;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (errors > 0) {
    if (errors & ERR_WIFI) {
      setNeoPixelColor(255, 255, 0);  // Yellow: WiFi
    } else if (errors & ERR_RTC) {
      setNeoPixelColor(128, 0, 128);  // Purple: RTC
    } else if ((errors & ERR_TEMP_INT) || (errors & ERR_TEMP_EXT)) {
      setNeoPixelColor(255, 0, 0);  // Red: Sensor
    } else if (errors & ERR_NTP) {
      setNeoPixelColor(0, 0, 255);  // Blue: NTP
    } else {
      setNeoPixelColor(255, 255, 255);  // White: General
    }
  } else if (ov1 || ov2) {
    setNeoPixelColor(0, 255, 255);  // Cyan: Override
  } else {
    setNeoPixelColor(0, 0, 0);  // Off
  }
}

// --- Thread-Safe Time Reader ---
bool getRTCTime(struct tm* tm_info) {
  bool valid = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    valid = sysState.validTimeSync;
    xSemaphoreGive(stateMutex);
  }
  if (!valid) return false;
  return getLocalTime(tm_info, 0);  // Non-blocking
}

// --- In-Memory Log Ring Buffer Implementation ---
void storeLogEntry(const char* msg) {
  if (!msg || strlen(msg) == 0) return;

  char timeStr[24];
  struct tm timeinfo;
  if (getRTCTime(&timeinfo)) {
    snprintf(timeStr, sizeof(timeStr), "%02d/%02d/%04d %02d:%02d:%02d",
             timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900,
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  } else {
    strlcpy(timeStr, "00/00/0000 00:00:00", sizeof(timeStr));
  }

  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    StaticLogEntry& entry = logRingBuffer[logHead];
    entry.id = logIdCounter++;
    if (logIdCounter >= 2000000000UL) logIdCounter = 0;
    strlcpy(entry.timestamp, timeStr, sizeof(entry.timestamp));
    strlcpy(entry.message, msg, sizeof(entry.message));

    logHead = (logHead + 1) % MAX_LOG_ENTRIES;
    if (logCount < MAX_LOG_ENTRIES) {
      logCount++;
    }
    logsDirty = true;
    xSemaphoreGive(logMutex);
  }
}

void storeLogEntry(const String& msg) {
  storeLogEntry(msg.c_str());
}

// Load logs from LittleFS once during boot
void loadLogsFromFs() {
  if (!sysState.spiffsInitialized) return;
  if (xSemaphoreTake(littleFsMutex, pdMS_TO_TICKS(1000)) != pdTRUE) return;

  File file = LittleFS.open("/logs.json", "r");
  if (!file) {
    xSemaphoreGive(littleFsMutex);
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, file);
  file.close();
  xSemaphoreGive(littleFsMutex);

  if (err) return;

  JsonArray arr = doc["logs"].as<JsonArray>();
  if (arr.isNull()) return;

  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
    logCount = 0;
    logHead = 0;
    for (JsonObject obj : arr) {
      StaticLogEntry& entry = logRingBuffer[logHead];
      entry.id = obj["id"] | (uint32_t)logCount;
      strlcpy(entry.timestamp, obj["timestamp"] | "00/00/0000 00:00:00", sizeof(entry.timestamp));
      strlcpy(entry.message, obj["message"] | "", sizeof(entry.message));
      logHead = (logHead + 1) % MAX_LOG_ENTRIES;
      if (logCount < MAX_LOG_ENTRIES) logCount++;
    }
    logIdCounter = logCount;
    logsDirty = false;
    xSemaphoreGive(logMutex);
  }
}

// Flush logs to LittleFS cleanly without JSON deserialization
void flushLogsToFs() {
  if (!sysState.spiffsInitialized || !logsDirty) return;

  if (xSemaphoreTake(littleFsMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(200)) != pdTRUE) {
    xSemaphoreGive(littleFsMutex);
    return;
  }

  File file = LittleFS.open("/logs.json", "w");
  if (file) {
    file.print("{\"logs\":[");
    size_t start = (logCount == MAX_LOG_ENTRIES) ? logHead : 0;
    for (size_t i = 0; i < logCount; i++) {
      size_t idx = (start + i) % MAX_LOG_ENTRIES;
      const StaticLogEntry& e = logRingBuffer[idx];
      if (i > 0) file.print(",");
      file.printf("{\"id\":%u,\"timestamp\":\"%s\",\"message\":\"", e.id, e.timestamp);
      // Escape JSON message characters
      for (const char* p = e.message; *p; p++) {
        if (*p == '"') file.print("\\\"");
        else if (*p == '\\') file.print("\\\\");
        else if (*p == '\n') file.print("\\n");
        else if (*p == '\r') continue;
        else file.print(*p);
      }
      file.print("\"}");
    }
    file.print("]}");
    file.close();
    logsDirty = false;
  }

  xSemaphoreGive(logMutex);
  xSemaphoreGive(littleFsMutex);
}

// Stream logs directly into an HTTP response (0 heap allocations)
void streamLogsJson(WebServer& srv) {
  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(200)) != pdTRUE) {
    srv.send(503, "application/json", "{\"error\":\"Log buffer busy\"}");
    return;
  }

  srv.setContentLength(CONTENT_LENGTH_UNKNOWN);
  srv.sendHeader("Connection", "close");
  srv.send(200, "application/json", "");
  srv.sendContent("{\"logs\":[");

  size_t start = (logCount == MAX_LOG_ENTRIES) ? logHead : 0;
  char chunk[256];
  for (size_t i = 0; i < logCount; i++) {
    size_t idx = (start + i) % MAX_LOG_ENTRIES;
    const StaticLogEntry& e = logRingBuffer[idx];
    int len = snprintf(chunk, sizeof(chunk), "%s{\"id\":%u,\"timestamp\":\"%s\",\"message\":\"",
                       (i > 0) ? "," : "", e.id, e.timestamp);
    srv.sendContent(chunk);

    // Stream message with basic escaping
    String escMsg;
    escMsg.reserve(strlen(e.message) + 8);
    for (const char* p = e.message; *p; p++) {
      if (*p == '"') escMsg += "\\\"";
      else if (*p == '\\') escMsg += "\\\\";
      else if (*p == '\n') escMsg += "\\n";
      else if (*p == '\r') continue;
      else escMsg += *p;
    }
    escMsg += "\"}";
    srv.sendContent(escMsg);
  }

  srv.sendContent("]}");
  xSemaphoreGive(logMutex);
}

// --- Relay Hardware Synchronization (Physical Switch Priority Guaranteed) ---
void syncRelayHardware() {
  bool ov1, ov2, feed, r1, r2, r3, r4;

  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    ov2 = sysState.overrideRelay2;
    feed = sysState.feedingModeActive;
    r1 = sysState.relay1State;
    r2 = sysState.relay2State;
    r3 = sysState.relay3State;
    r4 = sysState.relay4State;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  // Switch 1 Priority: Force Wavemaker & Air Pump ON immediately
  if (ov1) {
    digitalWrite(relay1, LOW);  // ON
    digitalWrite(relay3, LOW);  // ON
  } else if (feed) {
    // Paused during feeding mode when switch 1 is not overriding
    digitalWrite(relay1, HIGH);  // OFF
    digitalWrite(relay3, HIGH);  // OFF
  } else {
    digitalWrite(relay1, r1 ? LOW : HIGH);
    digitalWrite(relay3, r3 ? LOW : HIGH);
  }

  // Switch 2 Priority: Force Lights ON immediately
  if (ov2) {
    digitalWrite(relay2, LOW);  // ON
    digitalWrite(relay4, LOW);  // ON
  } else {
    if (!lightStrobe.active) {
      digitalWrite(relay2, r2 ? LOW : HIGH);
    }
    digitalWrite(relay4, r4 ? LOW : HIGH);
  }
}

// --- Relay Control ---
void activateRelay(int relayNum, bool manual) {
  bool ov1, ov2;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    ov2 = sysState.overrideRelay2;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (!manual) {
    if ((relayNum == 1 && ov1) || (relayNum == 2 && ov2) || (relayNum == 3 && ov1)) {
      return;
    }
  }

  switch (relayNum) {
    case 1:
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.relay1State = true;
        xSemaphoreGive(stateMutex);
      }
      syncRelayHardware();
      storeLogEntry("Wavemaker activated.");
      break;

    case 2:
      // Start non-blocking color strobe sequence for main lights
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.relay4State = true;
        xSemaphoreGive(stateMutex);
      }
      digitalWrite(relay4, LOW);

      lightStrobe.active = true;
      lightStrobe.step = 0;
      lightStrobe.nextStepTime = millis() + TOGGLE_DELAY;
      digitalWrite(relay2, HIGH);
      break;

    case 3:
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.relay3State = true;
        xSemaphoreGive(stateMutex);
      }
      syncRelayHardware();
      storeLogEntry("Air Pump activated.");
      break;
  }

  requestWsBroadcast();
}

void deactivateRelay(int relayNum, bool manual) {
  bool ov1, ov2;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    ov2 = sysState.overrideRelay2;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (!manual) {
    if ((relayNum == 1 && ov1) || (relayNum == 2 && ov2) || (relayNum == 3 && ov1)) {
      return;
    }
  }

  switch (relayNum) {
    case 1:
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.relay1State = false;
        xSemaphoreGive(stateMutex);
      }
      syncRelayHardware();
      storeLogEntry("Wavemaker deactivated.");
      break;

    case 2:
      lightStrobe.active = false;
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.relay2State = false;
        sysState.relay4State = false;
        xSemaphoreGive(stateMutex);
      }
      digitalWrite(relay2, HIGH);
      digitalWrite(relay4, HIGH);
      storeLogEntry("Lights deactivated.");
      break;

    case 3:
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.relay3State = false;
        xSemaphoreGive(stateMutex);
      }
      syncRelayHardware();
      storeLogEntry("Air Pump deactivated.");
      break;
  }

  requestWsBroadcast();
}

// --- WebSocket Broadcast (Zero Heap Allocation) ---
void broadcastRelayStates() {
  SystemState s;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    s = sysState;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  long timeRemaining = 0;
  if (s.feedingModeActive) {
    unsigned long now = millis();
    if (s.feedingModeEndTime > now) {
      timeRemaining = (long)((s.feedingModeEndTime - now) / 1000UL);
    }
  }

  float internalRaw = s.waterTemp - sensorCalibration.internalOffset;
  float externalRaw = s.externalTemp - sensorCalibration.externalOffset;

  char msg[384];
  snprintf(msg, sizeof(msg),
           "{\"relay1\":%s,\"relay2\":%s,\"relay3\":%s,"
           "\"temperature\":%.1f,\"externalTemperature\":%.1f,\"externalHumidity\":%.1f,"
           "\"internalRawTemp\":%.2f,\"externalRawTemp\":%.2f,"
           "\"override1\":%s,\"override2\":%s,"
           "\"feedingModeActive\":%s,\"feedingModeTimeRemaining\":%ld,"
           "\"relay1Name\":\"WaveMaker\",\"relay2Name\":\"Light\",\"relay3Name\":\"Air Pump\"}",
           (s.relay1State || s.overrideRelay1) ? "true" : "false",
           (s.relay2State || s.overrideRelay2) ? "true" : "false",
           (s.relay3State || s.overrideRelay1) ? "true" : "false",
           s.waterTemp, s.externalTemp, s.externalHumidity,
           internalRaw, externalRaw,
           s.overrideRelay1 ? "true" : "false",
           s.overrideRelay2 ? "true" : "false",
           s.feedingModeActive ? "true" : "false",
           timeRemaining);

  webSocket.broadcastTXT(msg);
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    SystemState s;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      s = sysState;
      xSemaphoreGive(stateMutex);
    } else {
      return;
    }

    long timeRemaining = 0;
    if (s.feedingModeActive) {
      unsigned long now = millis();
      if (s.feedingModeEndTime > now) {
        timeRemaining = (long)((s.feedingModeEndTime - now) / 1000UL);
      }
    }

    float internalRaw = s.waterTemp - sensorCalibration.internalOffset;
    float externalRaw = s.externalTemp - sensorCalibration.externalOffset;

    char msg[384];
    snprintf(msg, sizeof(msg),
             "{\"relay1\":%s,\"relay2\":%s,\"relay3\":%s,"
             "\"temperature\":%.1f,\"externalTemperature\":%.1f,\"externalHumidity\":%.1f,"
             "\"internalRawTemp\":%.2f,\"externalRawTemp\":%.2f,"
             "\"override1\":%s,\"override2\":%s,"
             "\"feedingModeActive\":%s,\"feedingModeTimeRemaining\":%ld,"
             "\"relay1Name\":\"WaveMaker\",\"relay2Name\":\"Light\",\"relay3Name\":\"Air Pump\"}",
             (s.relay1State || s.overrideRelay1) ? "true" : "false",
             (s.relay2State || s.overrideRelay2) ? "true" : "false",
             (s.relay3State || s.overrideRelay1) ? "true" : "false",
             s.waterTemp, s.externalTemp, s.externalHumidity,
             internalRaw, externalRaw,
             s.overrideRelay1 ? "true" : "false",
             s.overrideRelay2 ? "true" : "false",
             s.feedingModeActive ? "true" : "false",
             timeRemaining);

    webSocket.sendTXT(num, msg);
  }
}

// --- OLED Display Rendering (Thread-Safe with Dirty Tracking) ---
void updateOLED(bool forceRedraw) {
  SystemState s;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    s = sysState;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  static float lastRenderedWater = -999.0f;
  static float lastRenderedExt = -999.0f;
  static float lastRenderedHum = -999.0f;
  static uint16_t lastRenderedActiveErr = 0xFFFF;
  static uint16_t lastRenderedAckErr = 0xFFFF;
  static bool lastRenderedOledState = false;
  static bool lastRenderedBlink = false;

  bool stateChanged = forceRedraw || (s.oledPhysicalState != lastRenderedOledState) || (fabs(s.waterTemp - lastRenderedWater) >= 0.05f) || (fabs(s.externalTemp - lastRenderedExt) >= 0.05f) || (fabs(s.externalHumidity - lastRenderedHum) >= 0.5f) || (s.activeErrors != lastRenderedActiveErr) || (s.acknowledgedErrors != lastRenderedAckErr) || (s.oledBlinkState != lastRenderedBlink);

  if (!stateChanged) return;

  if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;

  if (!s.oledPhysicalState) {
    if (lastRenderedOledState) {
      display.clearDisplay();
      display.display();
      lastRenderedOledState = false;
    }
    xSemaphoreGive(i2cMutex);
    return;
  }

  display.clearDisplay();
  display.drawFastVLine(63, 0, SCREEN_HEIGHT, SH110X_WHITE);
  display.setTextSize(1);
  display.setCursor(12, 0);
  display.print("WATER");
  display.setCursor(74, 0);
  display.print("AMBIENT");
  display.drawFastHLine(0, 10, 63, SH110X_WHITE);
  display.drawFastHLine(65, 10, 63, SH110X_WHITE);

  // Water Temp / Error
  if (s.activeErrors & ERR_TEMP_INT) {
    if (s.oledBlinkState) {
      display.setTextSize(4);
      display.setCursor(16, 20);
      display.print("E");
    }
  } else if (s.acknowledgedErrors & ERR_TEMP_INT) {
    display.setTextSize(4);
    display.setCursor(8, 20);
    display.print("--");
  } else {
    char intBuf[8];
    dtostrf(s.waterTemp, 4, 1, intBuf);
    display.setTextSize(2);
    int intNumW = strlen(intBuf) * 12;
    int intX = max(0, (62 - intNumW) / 2);
    display.setCursor(intX, 31);
    display.print(intBuf);
    display.drawCircle(intX + intNumW + 3, 31 + 4, 3, SH110X_WHITE);
  }

  // Ambient Temp / Humidity / Error
  if (s.activeErrors & ERR_TEMP_EXT) {
    if (s.oledBlinkState) {
      display.setTextSize(4);
      display.setCursor(79, 20);
      display.print("E");
    }
  } else if (s.acknowledgedErrors & ERR_TEMP_EXT) {
    display.setTextSize(4);
    display.setCursor(71, 20);
    display.print("--");
  } else {
    char extBuf[8];
    dtostrf(s.externalTemp, 4, 1, extBuf);
    display.setTextSize(2);
    int extNumW = strlen(extBuf) * 12;
    int extX = 65 + max(0, (62 - extNumW) / 2);
    display.setCursor(extX, 20);
    display.print(extBuf);
    display.drawCircle(extX + extNumW + 3, 20 + 4, 3, SH110X_WHITE);

    char humBuf[8];
    dtostrf(s.externalHumidity, 4, 1, humBuf);
    strcat(humBuf, "%");
    int humNumW = strlen(humBuf) * 12;
    int humX = 65 + max(0, (62 - humNumW) / 2);
    display.setCursor(humX, 43);
    display.print(humBuf);
  }

  display.display();
  xSemaphoreGive(i2cMutex);

  lastRenderedWater = s.waterTemp;
  lastRenderedExt = s.externalTemp;
  lastRenderedHum = s.externalHumidity;
  lastRenderedActiveErr = s.activeErrors;
  lastRenderedAckErr = s.acknowledgedErrors;
  lastRenderedOledState = s.oledPhysicalState;
  lastRenderedBlink = s.oledBlinkState;
}

void applyOledSchedule() {
  bool timeSync = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    timeSync = sysState.validTimeSync;
    xSemaphoreGive(stateMutex);
  }

  if (!timeSync) {
    if (sysState.oledPhysicalState) {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.oledPhysicalState = false;
        xSemaphoreGive(stateMutex);
      }
      updateOLED(true);
    }
    return;
  }

  bool newState = false;
  switch (displaySchedule.overrideMode) {
    case 1:
      newState = true;
      break;
    case 2:
      newState = false;
      break;
    default:
      if (!displaySchedule.enabled) {
        newState = true;
      } else {
        struct tm timeinfo;
        if (!getRTCTime(&timeinfo)) return;
        int nowMins = timeinfo.tm_hour * 60 + timeinfo.tm_min;
        int onMins = displaySchedule.onHour * 60 + displaySchedule.onMinute;
        int offMins = displaySchedule.offHour * 60 + displaySchedule.offMinute;
        if (onMins <= offMins) {
          newState = (nowMins >= onMins && nowMins < offMins);
        } else {
          newState = (nowMins >= onMins || nowMins < offMins);
        }
      }
      break;
  }

  if (newState != sysState.oledPhysicalState) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.oledPhysicalState = newState;
      xSemaphoreGive(stateMutex);
    }
    updateOLED(true);
  }
}

// --- Time Synchronization ---
void attemptTimeSync() {
  configTime(gmtOffset_sec, daylightOffset_sec, ntpConfig.server);

  struct tm timeinfo;
  bool synced = getLocalTime(&timeinfo, 10000);

  if (synced) {
    bool wasSynced = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      wasSynced = sysState.validTimeSync;
      sysState.validTimeSync = true;
      sysState.validDateSync = true;
      sysState.activeErrors &= ~ERR_NTP;
      sysState.acknowledgedErrors &= ~ERR_NTP;
      xSemaphoreGive(stateMutex);
    }

    if (!wasSynced) {
      storeLogEntry("Time and Date sync successful");
    }

    // Mirror to DS1307 under I2C lock
    if (sysState.rtcAvailable) {
      if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        rtc.adjust(DateTime(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                            timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec));
        xSemaphoreGive(i2cMutex);
        storeLogEntry("DS1307 updated from NTP");
      }
    }
  } else {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (!(sysState.activeErrors & ERR_NTP) && !(sysState.acknowledgedErrors & ERR_NTP)) {
        sysState.activeErrors |= ERR_NTP;
        storeLogEntry("Time sync failed.");
      }
      xSemaphoreGive(stateMutex);
    }
  }
}

// --- EEPROM Load & Save Implementations ---
void saveSchedulesToEEPROM() {
  int addr = SCHEDULE_START_ADDR;
  EEPROM.write(addr, (uint8_t)schedules.size());
  addr++;
  for (const Schedule& s : schedules) {
    EEPROM.put(addr, s);
    addr += SCHEDULE_SIZE;
  }
  EEPROM.commit();
}

void loadSchedulesFromEEPROM() {
  schedules.clear();
  int addr = SCHEDULE_START_ADDR;
  int count = EEPROM.read(addr);
  addr++;
  for (int i = 0; i < count && i < MAX_SCHEDULES; i++) {
    Schedule s;
    EEPROM.get(addr, s);
    schedules.push_back(s);
    addr += SCHEDULE_SIZE;
  }
}

void saveIpAllowlistToEEPROM() {
  int addr = IP_ALLOWLIST_ADDR;
  EEPROM.write(addr, (uint8_t)allowedIPs.size());
  addr++;
  for (const AllowedIP& ip : allowedIPs) {
    EEPROM.put(addr, ip);
    addr += sizeof(AllowedIP);
  }
  EEPROM.commit();
}

void loadIpAllowlistFromEEPROM() {
  allowedIPs.clear();
  int addr = IP_ALLOWLIST_ADDR;
  int count = EEPROM.read(addr);
  if (count == 255 || count < 0 || count > MAX_ALLOWED_IPS) {
    count = 0;
  }
  addr++;
  for (int i = 0; i < count; i++) {
    AllowedIP ip;
    EEPROM.get(addr, ip);
    ip.ip[15] = '\0';
    ip.note[15] = '\0';
    allowedIPs.push_back(ip);
    addr += sizeof(AllowedIP);
  }
}

void saveCalibrationSettings() {
  EEPROM.put(CALIBRATION_START_ADDR, sensorCalibration);
  EEPROM.commit();
  storeLogEntry("Sensor calibration settings saved to EEPROM");
}

void loadCalibrationSettings() {
  CalibrationData storedData;
  EEPROM.get(CALIBRATION_START_ADDR, storedData);
  if (storedData.internalOffset >= -10.0f && storedData.internalOffset <= 10.0f && storedData.externalOffset >= -10.0f && storedData.externalOffset <= 10.0f && storedData.externalHumidityOffset >= -100.0f && storedData.externalHumidityOffset <= 100.0f) {
    sensorCalibration = storedData;
  } else {
    sensorCalibration = { 0.0f, 0.0f, 0.0f };
    storeLogEntry("Using default sensor calibration settings");
    saveCalibrationSettings();
  }
}

void saveDisplaySchedule() {
  displaySchedule.magic = 0xDA;
  EEPROM.put(DISPLAY_SCHEDULE_ADDR, displaySchedule);
  EEPROM.commit();
  storeLogEntry("Display schedule saved to EEPROM");
}

void loadDisplaySchedule() {
  DisplaySchedule stored;
  EEPROM.get(DISPLAY_SCHEDULE_ADDR, stored);
  if (stored.magic == 0xDA && stored.onHour >= 0 && stored.onHour <= 23 && stored.onMinute >= 0 && stored.onMinute <= 59 && stored.offHour >= 0 && stored.offHour <= 23 && stored.offMinute >= 0 && stored.offMinute <= 59 && stored.overrideMode <= 2) {
    displaySchedule = stored;
  } else {
    saveDisplaySchedule();
    storeLogEntry("Using default display schedule");
  }
}

void saveEmailConfig() {
  emailConfig.magic = 0xE2;
  EEPROM.put(EMAIL_CONFIG_ADDR, emailConfig);
  EEPROM.commit();
  storeLogEntry("Email config saved to EEPROM");
}

void loadEmailConfig() {
  EmailConfig stored;
  EEPROM.get(EMAIL_CONFIG_ADDR, stored);
  if (stored.magic == 0xE2) {
    emailConfig = stored;
  } else {
    saveEmailConfig();
    storeLogEntry("Using default email config");
  }
}

void saveDockerConfig() {
  dockerConfig.magic = 0xD1;
  EEPROM.put(DOCKER_CONFIG_ADDR, dockerConfig);
  EEPROM.commit();
  storeLogEntry("Docker config saved to EEPROM");
}

void loadDockerConfig() {
  DockerConfig stored;
  EEPROM.get(DOCKER_CONFIG_ADDR, stored);
  if (stored.magic == 0xD1) {
    dockerConfig = stored;
  } else {
    saveDockerConfig();
    storeLogEntry("Using default docker config");
  }
}

void saveThemeConfig() {
  themeConfig.magic = 0xDC;
  EEPROM.put(THEME_CONFIG_ADDR, themeConfig);
  EEPROM.commit();
}

void loadThemeConfig() {
  ThemeConfig stored;
  EEPROM.get(THEME_CONFIG_ADDR, stored);
  if (stored.magic == 0xDC) {
    themeConfig = stored;
  } else {
    saveThemeConfig();
    storeLogEntry("Using default theme config");
  }
}

void saveAuthConfig() {
  authConfig.magic = 0xA1;
  EEPROM.put(AUTH_CONFIG_ADDR, authConfig);
  EEPROM.commit();
  storeLogEntry("Auth config saved to EEPROM");
}

void loadAuthConfig() {
  AuthConfig stored;
  EEPROM.get(AUTH_CONFIG_ADDR, stored);
  if (stored.magic == 0xA1 && strlen(stored.username) > 0 && strlen(stored.password) > 0) {
    authConfig = stored;
  } else {
    strlcpy(authConfig.username, "Admin", sizeof(authConfig.username));
    strlcpy(authConfig.password, "Admin", sizeof(authConfig.password));
    saveAuthConfig();
    storeLogEntry("Using default auth config");
  }
}

void saveWifiConfig() {
  wifiConfig.magic = 0xA1;
  EEPROM.put(WIFI_CONFIG_ADDR, wifiConfig);
  EEPROM.commit();
}

void loadWifiConfig() {
  WifiConfig stored;
  EEPROM.get(WIFI_CONFIG_ADDR, stored);
  if (stored.magic == 0xA1) {
    wifiConfig = stored;
  } else {
    wifiConfig.magic = 0xA1;
    wifiConfig.ssid[0] = '\0';
    wifiConfig.password[0] = '\0';
    wifiConfig.apSsid[0] = '\0';
    wifiConfig.apPassword[0] = '\0';
    saveWifiConfig();
  }
}

void saveNtpConfig() {
  ntpConfig.magic = 0xA2;
  EEPROM.put(NTP_CONFIG_ADDR, ntpConfig);
  EEPROM.commit();
}

void loadNtpConfig() {
  NtpConfig stored;
  EEPROM.get(NTP_CONFIG_ADDR, stored);
  if (stored.magic == 0xA2) {
    ntpConfig = stored;
  } else {
    ntpConfig.magic = 0xA2;
    strlcpy(ntpConfig.server, fallbackNtpServer, sizeof(ntpConfig.server));
    saveNtpConfig();
  }
}

void saveAutoRebootConfig() {
  autoRebootConfig.magic = 0xA2;
  EEPROM.put(AUTO_REBOOT_CONFIG_ADDR, autoRebootConfig);
  EEPROM.commit();
}

void loadAutoRebootConfig() {
  EEPROM.get(AUTO_REBOOT_CONFIG_ADDR, autoRebootConfig);
  if (autoRebootConfig.magic != 0xA2) {
    autoRebootConfig.magic = 0xA2;
    autoRebootConfig.enabled = false;
    autoRebootConfig.hour = 3;
    autoRebootConfig.minute = 0;
    for (int i = 0; i < 7; i++) {
      autoRebootConfig.days[i] = (i == 0);  // Sunday
    }
  }
}

// --- Emergency Physical Switch Debounce Engine ---
void checkoverride1() {
  bool currentReading = (digitalRead(switch1Pin) == LOW);
  if (currentReading != switch1LastState) {
    if (currentReading) {
      switch1PressStartTime = millis();
    }
    switch1LastState = currentReading;
  }

  bool ov1;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (currentReading && !ov1 && (millis() - switch1PressStartTime >= HOLD_DURATION)) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.overrideRelay1 = true;
      if (!sysState.relay1State) sysState.relay1State = true;
      if (!sysState.relay3State) sysState.relay3State = true;
      xSemaphoreGive(stateMutex);
    }
    syncRelayHardware();
    storeLogEntry("Wavemaker and Air Pump override activated");
    requestWsBroadcast();
  } else if (!currentReading && ov1) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.overrideRelay1 = false;
      xSemaphoreGive(stateMutex);
    }
    syncRelayHardware();
    storeLogEntry("Wavemaker and Air Pump override deactivated");
    requestWsBroadcast();
  }
}

void checkoverride2() {
  bool currentReading = (digitalRead(switch2Pin) == LOW);
  if (currentReading != switch2LastState) {
    if (currentReading) {
      switch2PressStartTime = millis();
    }
    switch2LastState = currentReading;
  }

  bool ov2;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    ov2 = sysState.overrideRelay2;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (currentReading && !ov2 && (millis() - switch2PressStartTime >= HOLD_DURATION)) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.overrideRelay2 = true;
      sysState.relay2State = true;
      sysState.relay4State = true;
      xSemaphoreGive(stateMutex);
    }
    syncRelayHardware();
    storeLogEntry("Lights override activated");
    requestWsBroadcast();
  } else if (!currentReading && ov2) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.overrideRelay2 = false;
      xSemaphoreGive(stateMutex);
    }
    syncRelayHardware();
    storeLogEntry("Lights override deactivated");
    requestWsBroadcast();
  }
}

// --- Schedule Checking Engines ---
void checkSchedules() {
  struct tm timeinfo;
  if (!getRTCTime(&timeinfo)) return;

  int hours = timeinfo.tm_hour;
  int minutes = timeinfo.tm_min;
  int seconds = timeinfo.tm_sec;
  int weekdayIndex = timeinfo.tm_wday;

  for (const Schedule& schedule : schedules) {
    if (!schedule.enabled || !schedule.daysOfWeek[weekdayIndex]) continue;

    if (hours == schedule.onHour && minutes == schedule.onMinute && seconds == 0) {
      activateRelay(schedule.relayNumber, false);
    } else if (hours == schedule.offHour && minutes == schedule.offMinute && seconds == 0) {
      deactivateRelay(schedule.relayNumber, false);
    }
  }
}

void checkScheduleslaunch() {
  struct tm timeinfo;
  if (!getRTCTime(&timeinfo)) return;

  int hours = timeinfo.tm_hour;
  int minutes = timeinfo.tm_min;
  unsigned long currentTime = hours * 60 + minutes;
  int weekdayIndex = timeinfo.tm_wday;

  bool relay1ShouldBeOn = false;
  bool relay2ShouldBeOn = false;
  bool relay3ShouldBeOn = false;

  for (const Schedule& schedule : schedules) {
    if (!schedule.enabled || !schedule.daysOfWeek[weekdayIndex]) continue;

    unsigned long onMinutes = schedule.onHour * 60 + schedule.onMinute;
    unsigned long offMinutes = schedule.offHour * 60 + schedule.offMinute;

    bool shouldBeOn = false;
    if (offMinutes > onMinutes) {
      shouldBeOn = (currentTime >= onMinutes && currentTime < offMinutes);
    } else {
      shouldBeOn = (currentTime >= onMinutes || currentTime < offMinutes);
    }

    if (schedule.relayNumber == 1) relay1ShouldBeOn |= shouldBeOn;
    else if (schedule.relayNumber == 2) relay2ShouldBeOn |= shouldBeOn;
    else if (schedule.relayNumber == 3) relay3ShouldBeOn |= shouldBeOn;
  }

  bool ov1 = sysState.overrideRelay1;
  bool ov2 = sysState.overrideRelay2;

  if (!ov1) {
    if (relay1ShouldBeOn && !sysState.relay1State) activateRelay(1, false);
    else if (!relay1ShouldBeOn && sysState.relay1State) deactivateRelay(1, false);

    if (relay3ShouldBeOn && !sysState.relay3State) activateRelay(3, false);
    else if (!relay3ShouldBeOn && sysState.relay3State) deactivateRelay(3, false);
  }

  if (!ov2) {
    if (relay2ShouldBeOn && !sysState.relay2State) activateRelay(2, false);
    else if (!relay2ShouldBeOn && sysState.relay2State) deactivateRelay(2, false);
  }
}

void checkTemporarySchedules() {
  struct tm timeinfo;
  if (!getRTCTime(&timeinfo)) return;

  int hours = timeinfo.tm_hour;
  int minutes = timeinfo.tm_min;
  int seconds = timeinfo.tm_sec;

  for (auto it = temporarySchedules.begin(); it != temporarySchedules.end();) {
    TemporarySchedule& schedule = *it;
    bool shouldRemove = false;

    if (!schedule.enabled) {
      ++it;
      continue;
    }

    if (schedule.hasOnTime && !schedule.onFired && hours == schedule.onHour && minutes == schedule.onMinute && seconds <= 1) {
      activateRelay(schedule.relayNumber, false);
      schedule.onFired = true;
    }

    if (schedule.hasOffTime && !schedule.offFired && hours == schedule.offHour && minutes == schedule.offMinute && seconds <= 1) {
      deactivateRelay(schedule.relayNumber, false);
      schedule.offFired = true;
    }

    if (schedule.hasOnTime && schedule.hasOffTime) {
      if (schedule.onFired && schedule.offFired) shouldRemove = true;
    } else if (schedule.hasOnTime) {
      if (schedule.onFired) shouldRemove = true;
    } else if (schedule.hasOffTime) {
      if (schedule.offFired) shouldRemove = true;
    }

    if (shouldRemove) {
      char buf[64];
      snprintf(buf, sizeof(buf), "Temporary schedule ID %d completed and removed", schedule.id);
      storeLogEntry(buf);
      it = temporarySchedules.erase(it);
    } else {
      ++it;
    }
  }
}

// --- Non-Blocking Sensor Polling Implementations ---
void pollSensorsNonBlocking() {
  unsigned long now = millis();

  // 1) DS18B20 Water Temperature (2-Phase Non-Blocking: Request -> Wait 750ms -> Read)
  if (dsState == DS_IDLE) {
    if (now - lastTempPoll >= 20000) {
      if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        sensors.requestTemperatures();
        dsRequestTime = millis();
        dsState = DS_WAITING;
        xSemaphoreGive(sensorMutex);
      }
    }
  } else if (dsState == DS_WAITING) {
    if (now - dsRequestTime >= 750) {
      float tempC = DEVICE_DISCONNECTED_C;
      if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        tempC = sensors.getTempCByIndex(0);
        xSemaphoreGive(sensorMutex);
      }
      dsState = DS_IDLE;
      lastTempPoll = millis();

      if (tempC != DEVICE_DISCONNECTED_C && tempC > -50.0f && tempC < 110.0f) {
        float calTemp = tempC + sensorCalibration.internalOffset;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.waterTemp = calTemp;
          sysState.internalRaw = tempC;
          sysState.activeErrors &= ~ERR_TEMP_INT;
          sysState.acknowledgedErrors &= ~ERR_TEMP_INT;
          xSemaphoreGive(stateMutex);
        }
        consecutiveTempFailures = 0;
        requestWsBroadcast();
        requestOledUpdate();
      } else {
        consecutiveTempFailures++;
        if (consecutiveTempFailures >= MAX_TEMP_FAILURES) {
          bool shouldEmail = false;
          if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            if (!(sysState.activeErrors & ERR_TEMP_INT) && !(sysState.acknowledgedErrors & ERR_TEMP_INT)) {
              sysState.activeErrors |= ERR_TEMP_INT;
              shouldEmail = true;
            } else if (!(sysState.acknowledgedErrors & ERR_TEMP_INT)) {
              sysState.activeErrors |= ERR_TEMP_INT;
            }
            xSemaphoreGive(stateMutex);
          }
          if (shouldEmail) {
            char failBuf[64];
            snprintf(failBuf, sizeof(failBuf), "Error: Water Temp sensor failed %d times", consecutiveTempFailures);
            storeLogEntry(failBuf);
            sendEmailWithLogs("Water Temperature Sensor Error");
          }
          requestOledUpdate();
        }
      }
    }
  }

  // 2) DHT22 Ambient Temperature and Humidity (Every 60s)
  if (now - lastExternalTempPoll >= 60000) {
    float tempC = NAN;
    float hum = NAN;
    if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      tempC = externalSensors.readTemperature();
      hum = externalSensors.readHumidity();
      xSemaphoreGive(sensorMutex);
    }
    lastExternalTempPoll = millis();

    if (!isnan(tempC) && !isnan(hum)) {
      float calTemp = tempC + sensorCalibration.externalOffset;
      float calHum = hum + sensorCalibration.externalHumidityOffset;
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.externalTemp = calTemp;
        sysState.externalHumidity = calHum;
        sysState.externalRaw = tempC;
        sysState.externalHumRaw = hum;
        if (sysState.activeErrors & ERR_TEMP_EXT) {
          storeLogEntry("Ambient temperature sensor restored");
        }
        sysState.activeErrors &= ~ERR_TEMP_EXT;
        sysState.acknowledgedErrors &= ~ERR_TEMP_EXT;
        xSemaphoreGive(stateMutex);
      }
      consecutiveExternalTempFailures = 0;
      requestWsBroadcast();
      requestOledUpdate();
    } else {
      consecutiveExternalTempFailures++;
      if (consecutiveExternalTempFailures >= MAX_EXTERNAL_TEMP_FAILURES) {
        bool shouldEmail = false;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          if (!(sysState.activeErrors & ERR_TEMP_EXT) && !(sysState.acknowledgedErrors & ERR_TEMP_EXT)) {
            sysState.activeErrors |= ERR_TEMP_EXT;
            shouldEmail = true;
          } else if (!(sysState.acknowledgedErrors & ERR_TEMP_EXT)) {
            sysState.activeErrors |= ERR_TEMP_EXT;
          }
          xSemaphoreGive(stateMutex);
        }
        if (shouldEmail) {
          char failBuf[64];
          snprintf(failBuf, sizeof(failBuf), "Error: Ambient Temp sensor failed %d times", consecutiveExternalTempFailures);
          storeLogEntry(failBuf);
          sendEmailWithLogs("Ambient Temperature Sensor Error");
        }
        requestOledUpdate();
      }
    }
  }
}

// Immediate raw temperature reading for calibration / status
void tempTemperature() {
  if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
    sensors.requestTemperatures();
    float tempC = sensors.getTempCByIndex(0);
    float externalTempC = externalSensors.readTemperature();
    float hum = externalSensors.readHumidity();
    xSemaphoreGive(sensorMutex);

    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (tempC != DEVICE_DISCONNECTED_C && tempC > -50.0f && tempC < 110.0f) {
        sysState.waterTemp = tempC + sensorCalibration.internalOffset;
        sysState.internalRaw = tempC;
      }
      if (!isnan(externalTempC)) {
        sysState.externalTemp = externalTempC + sensorCalibration.externalOffset;
        sysState.externalRaw = externalTempC;
      }
      if (!isnan(hum)) {
        sysState.externalHumidity = hum + sensorCalibration.externalHumidityOffset;
        sysState.externalHumRaw = hum;
      }
      xSemaphoreGive(stateMutex);
    }
  }
}

// --- Heap-Safe Email Dispatch ---
void sendEmailWithLogs(const char* trigger) {
  if (!emailConfig.enabled || !WiFi.isConnected() || emailInProgress) return;

  // Protect against mbedTLS out-of-memory crash: require at least 45KB contiguous heap
  size_t freeHeap = ESP.getFreeHeap();
  if (freeHeap < 45000) {
    char warn[64];
    snprintf(warn, sizeof(warn), "Email skipped: Low heap (%u bytes)", (unsigned int)freeHeap);
    storeLogEntry(warn);
    return;
  }

  emailInProgress = true;
  tempTemperature();

  SystemState s;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    s = sysState;
    xSemaphoreGive(stateMutex);
  }

  char formattedTime[24] = "Unknown";
  struct tm timeinfo;
  if (getRTCTime(&timeinfo)) {
    snprintf(formattedTime, sizeof(formattedTime), "%02d:%02d:%02d",
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  }

  // Generate logs attachment directly from memory ring buffer without file overhead
  String logAttachment;
  logAttachment.reserve(2500);
  logAttachment = "{\"logs\":[";
  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
    size_t start = (logCount == MAX_LOG_ENTRIES) ? logHead : 0;
    for (size_t i = 0; i < logCount; i++) {
      size_t idx = (start + i) % MAX_LOG_ENTRIES;
      const StaticLogEntry& e = logRingBuffer[idx];
      if (i > 0) logAttachment += ",";
      logAttachment += "{\"id\":";
      logAttachment += String(e.id);
      logAttachment += ",\"timestamp\":\"";
      logAttachment += e.timestamp;
      logAttachment += "\",\"message\":\"";
      for (const char* p = e.message; *p; p++) {
        if (*p == '"') logAttachment += "\\\"";
        else if (*p == '\\') logAttachment += "\\\\";
        else if (*p == '\n') logAttachment += "\\n";
        else if (*p == '\r') continue;
        else logAttachment += *p;
      }
      logAttachment += "\"}";
    }
    xSemaphoreGive(logMutex);
  }
  logAttachment += "]}";

  ssl_client.stop();
  ssl_client.setInsecure();

  SMTPMessage message;
  message.headers.add(rfc822_from, "Aquarium Control <" + String(emailConfig.senderAccount) + ">");
  message.headers.add(rfc822_to, "User <" + String(emailConfig.recipient) + ">");
  message.headers.add(rfc822_subject, String(emailSubject) + " - " + trigger);

  char bodyBuf[600];
  snprintf(bodyBuf, sizeof(bodyBuf),
           "Aquarium Control System Report\n"
           "Event: %s\n"
           "Timestamp: %s\n\n"
           "System Status:\n"
           "Water Temperature: %.1f °C\n"
           "Ambient Temperature: %.1f °C\n"
           "External Humidity: %.1f %%\n"
           "Relay 1 (WaveMaker): %s\n"
           "Relay 2 (Light): %s\n"
           "Relay 3 (Air Pump): %s\n"
           "Override 1: %s\n"
           "Override 2: %s\n"
           "Total Active Errors: %d\n"
           "Total Acknowledged Errors: %d\n\n"
           "Full logs are attached as logs.json",
           trigger, formattedTime,
           s.waterTemp, s.externalTemp, s.externalHumidity,
           s.relay1State ? "ON" : "OFF",
           s.relay2State ? "ON" : "OFF",
           s.relay3State ? "ON" : "OFF",
           s.overrideRelay1 ? "Active" : "Inactive",
           s.overrideRelay2 ? "Active" : "Inactive",
           __builtin_popcount(s.activeErrors),
           __builtin_popcount(s.acknowledgedErrors));

  message.text.body(bodyBuf);
  message.text.charset("utf-8");
  message.text.transferEncoding("quoted-printable");
  message.timestamp = s.validTimeSync ? (time_t)time(NULL) : 0;

  Attachment attachment;
  attachment.filename = "logs.json";
  attachment.mime = "application/json";
  attachment.name = "logs";
  attachment.attach_file.blob = reinterpret_cast<const uint8_t*>(logAttachment.c_str());
  attachment.attach_file.blob_size = logAttachment.length();
  message.attachments.add(attachment, attach_type_attachment);

  resetWatchdog();
  bool success = false;
  if (smtp.connect(SMTP_HOST, SMTP_PORT)) {
    resetWatchdog();
    if (smtp.authenticate(emailConfig.senderAccount, emailConfig.senderPassword, readymail_auth_password)) {
      resetWatchdog();
      success = smtp.send(message);
    }
  }
  resetWatchdog();
  smtp.stop();

  if (success) {
    storeLogEntry("Email sent successfully with logs");
  } else {
    storeLogEntry("Failed to send email");
  }

  emailInProgress = false;
}

// --- Authentication Helper ---
bool checkAuthentication() {
  String clientIP = server.client().remoteIP().toString();
  if (clientIP.startsWith("192.168.4.")) {
    return true;
  }
  for (const auto& allowedIp : allowedIPs) {
    if (clientIP == String(allowedIp.ip)) {
      return true;
    }
  }
  if (!server.authenticate(authConfig.username, authConfig.password)) {
    server.requestAuthentication();
    return false;
  }
  return true;
}

// --- HTTP Route Handlers ---
void handleRoot() {
  if (!(wifiConfig.magic == 0xA1 && strlen(wifiConfig.ssid) > 0)) {
    server.sendHeader("Location", "/wifiConfig", true);
    server.send(302, "text/plain", "");
    return;
  }
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", mainPage);
}

void handleFavicon() {
  server.sendHeader("Cache-Control", "max-age=31536000");
  server.sendHeader("Connection", "close");
  server.send_P(200, "image/png", (const char*)favicon_png, favicon_png_len);
}

void handleLogsPage() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", logsPage);
}

void handleGetLogs() {
  streamLogsJson(server);
}

void handleDeviceSettingsPage() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", deviceSettingsPage);
}

void handleTempCtrlPage() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", tempctrl);
}

void handleTempSchedulesPage() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", tempschedules);
}

void handleSchedulesPage() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", mainSchedules);
}

void handleRelay1() {
  bool ov1, state;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    state = sysState.relay1State;
    xSemaphoreGive(stateMutex);
  } else {
    server.send(503, "application/json", "{\"error\":\"System busy\"}");
    return;
  }

  if (server.method() == HTTP_POST) {
    if (ov1) {
      server.sendHeader("Connection", "close");
      server.send(403, "application/json", "{\"error\":\"Physical override active\"}");
      return;
    }
    if (state) deactivateRelay(1, true);
    else activateRelay(1, true);

    state = sysState.relay1State;
    char res[32];
    snprintf(res, sizeof(res), "{\"state\":%s}", state ? "true" : "false");
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", res);
  } else {
    char res[32];
    snprintf(res, sizeof(res), "{\"state\":%s}", state ? "true" : "false");
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", res);
  }
}

void handleRelay2() {
  bool ov2, state;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov2 = sysState.overrideRelay2;
    state = sysState.relay2State;
    xSemaphoreGive(stateMutex);
  } else {
    server.send(503, "application/json", "{\"error\":\"System busy\"}");
    return;
  }

  if (server.method() == HTTP_POST) {
    if (ov2) {
      server.sendHeader("Connection", "close");
      server.send(403, "application/json", "{\"error\":\"Physical override active\"}");
      return;
    }
    if (state) deactivateRelay(2, true);
    else activateRelay(2, true);

    state = sysState.relay2State;
    char res[32];
    snprintf(res, sizeof(res), "{\"state\":%s}", state ? "true" : "false");
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", res);
  } else {
    char res[32];
    snprintf(res, sizeof(res), "{\"state\":%s}", state ? "true" : "false");
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", res);
  }
}

void handleRelay3() {
  bool ov1, state;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    state = sysState.relay3State;
    xSemaphoreGive(stateMutex);
  } else {
    server.send(503, "application/json", "{\"error\":\"System busy\"}");
    return;
  }

  if (server.method() == HTTP_POST) {
    if (ov1) {
      server.sendHeader("Connection", "close");
      server.send(403, "application/json", "{\"error\":\"Physical override active\"}");
      return;
    }
    if (state) deactivateRelay(3, true);
    else activateRelay(3, true);

    state = sysState.relay3State;
    char res[32];
    snprintf(res, sizeof(res), "{\"state\":%s}", state ? "true" : "false");
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", res);
  } else {
    char res[32];
    snprintf(res, sizeof(res), "{\"state\":%s}", state ? "true" : "false");
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", res);
  }
}

void handleFeedingModeToggle() {
  if (server.method() != HTTP_POST) {
    server.send(405, "text/plain", "Method Not Allowed");
    return;
  }
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Missing request body\"}");
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc.containsKey("action")) {
    server.send(400, "application/json", "{\"error\":\"Missing or invalid action field\"}");
    return;
  }

  const char* action = doc["action"];
  if (strcmp(action, "stop") == 0) {
    if (!sysState.feedingModeActive) {
      server.send(200, "application/json", "{\"status\":\"already_stopped\"}");
      return;
    }
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.feedingModeActive = false;
      xSemaphoreGive(stateMutex);
    }
    storeLogEntry("Feeding Mode ended manually");
    syncRelayHardware();
    requestWsBroadcast();
    server.send(200, "application/json", "{\"status\":\"stopped\"}");
    return;
  }

  if (strcmp(action, "start") == 0) {
    if (sysState.overrideRelay1 || sysState.overrideRelay2) {
      server.send(409, "application/json", "{\"error\":\"Cannot start Feeding Mode while physical override is active\"}");
      storeLogEntry("Feeding Mode start rejected: physical override is active");
      return;
    }

    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (sysState.feedingModeActive) {
        storeLogEntry("Feeding Mode reset while already active");
      } else {
        storeLogEntry("Feeding Mode activated for 5 minutes");
      }
      sysState.feedingModeActive = true;
      sysState.feedingModeEndTime = millis() + (5UL * 60UL * 1000UL);
      xSemaphoreGive(stateMutex);
    }

    syncRelayHardware();
    requestWsBroadcast();
    server.send(200, "application/json", "{\"status\":\"started\",\"duration\":5}");
    return;
  }

  server.send(400, "application/json", "{\"error\":\"Unknown action. Use start or stop\"}");
}

void handleBackupRestorePage() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", page_backup_restore);
}

void handleBackup() {
  JsonDocument doc;
  doc["version"] = FIRMWARE_VERSION;

  JsonArray scheds = doc["schedules"].to<JsonArray>();
  for (const Schedule& s : schedules) {
    JsonObject sched = scheds.add<JsonObject>();
    sched["relayNumber"] = s.relayNumber;
    sched["onHour"] = s.onHour;
    sched["onMinute"] = s.onMinute;
    sched["offHour"] = s.offHour;
    sched["offMinute"] = s.offMinute;
    JsonArray days = sched["daysOfWeek"].to<JsonArray>();
    for (int i = 0; i < 7; i++) {
      days.add(s.daysOfWeek[i]);
    }
    sched["enabled"] = s.enabled;
  }

  JsonObject calib = doc["sensorCalibration"].to<JsonObject>();
  calib["internalOffset"] = sensorCalibration.internalOffset;
  calib["externalOffset"] = sensorCalibration.externalOffset;

  JsonObject disp = doc["displaySchedule"].to<JsonObject>();
  disp["onHour"] = displaySchedule.onHour;
  disp["onMinute"] = displaySchedule.onMinute;
  disp["offHour"] = displaySchedule.offHour;
  disp["offMinute"] = displaySchedule.offMinute;
  disp["overrideMode"] = displaySchedule.overrideMode;

  JsonObject email = doc["emailConfig"].to<JsonObject>();
  email["enabled"] = emailConfig.enabled;
  email["senderAccount"] = emailConfig.senderAccount;
  email["senderPassword"] = emailConfig.senderPassword;
  email["recipient"] = emailConfig.recipient;

  JsonObject docker = doc["dockerConfig"].to<JsonObject>();
  docker["enabled"] = dockerConfig.enabled;

  JsonObject auth = doc["authConfig"].to<JsonObject>();
  auth["username"] = authConfig.username;
  auth["password"] = authConfig.password;

  JsonObject wifi = doc["wifiConfig"].to<JsonObject>();
  wifi["ssid"] = wifiConfig.ssid;
  wifi["password"] = wifiConfig.password;
  wifi["apSsid"] = strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid;
  wifi["apPassword"] = strlen(wifiConfig.apPassword) > 0 ? wifiConfig.apPassword : fallbackApPassword;

  JsonObject theme = doc["themeConfig"].to<JsonObject>();
  theme["isDarkMode"] = themeConfig.isDarkMode;

  JsonObject ntp = doc["ntpConfig"].to<JsonObject>();
  ntp["server"] = ntpConfig.server;

  JsonObject autoReboot = doc["autoRebootConfig"].to<JsonObject>();
  autoReboot["enabled"] = autoRebootConfig.enabled;
  autoReboot["hour"] = autoRebootConfig.hour;
  autoReboot["minute"] = autoRebootConfig.minute;
  JsonArray arDays = autoReboot["days"].to<JsonArray>();
  for (int i = 0; i < 7; i++) {
    arDays.add(autoRebootConfig.days[i]);
  }

  JsonArray ips = doc["allowedIPs"].to<JsonArray>();
  for (const auto& ip : allowedIPs) {
    JsonObject obj = ips.add<JsonObject>();
    obj["ip"] = ip.ip;
    obj["note"] = ip.note;
  }

  String output;
  serializeJson(doc, output);
  server.send(200, "application/json", output);
}

void handleRestoreCheck() {
  if (server.method() != HTTP_POST || !server.hasArg("plain")) {
    server.send(400, "text/plain", "Bad Request");
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"error\":\"Failed to parse JSON\"}");
    return;
  }

  const char* backupVersion = doc["version"] | "Unknown";
  bool versionMismatch = (strcmp(backupVersion, FIRMWARE_VERSION) != 0);

  JsonDocument responseDoc;
  responseDoc["versionMismatch"] = versionMismatch;
  responseDoc["backupVersion"] = backupVersion;
  responseDoc["currentVersion"] = FIRMWARE_VERSION;

  const char* expected[] = {
    "version", "schedules", "sensorCalibration", "displaySchedule", "emailConfig",
    "dockerConfig", "authConfig", "wifiConfig", "themeConfig", "ntpConfig",
    "autoRebootConfig", "allowedIPs"
  };
  int expectedCount = sizeof(expected) / sizeof(expected[0]);

  JsonArray ignoredFields = responseDoc["ignoredFields"].to<JsonArray>();
  JsonObject obj = doc.as<JsonObject>();
  for (JsonPair kv : obj) {
    bool found = false;
    for (int i = 0; i < expectedCount; i++) {
      if (strcmp(kv.key().c_str(), expected[i]) == 0) {
        found = true;
        break;
      }
    }
    if (!found) ignoredFields.add(kv.key().c_str());
  }

  JsonArray missingFields = responseDoc["missingFields"].to<JsonArray>();
  for (int i = 1; i < expectedCount; i++) {
    if (!doc.containsKey(expected[i])) {
      missingFields.add(expected[i]);
    }
  }

  String output;
  serializeJson(responseDoc, output);
  server.send(200, "application/json", output);
}

void handleRestore() {
  if (server.method() != HTTP_POST || !server.hasArg("plain")) {
    server.send(400, "text/plain", "Bad Request");
    return;
  }

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error) {
    server.send(400, "application/json", "{\"error\":\"Failed to parse JSON\"}");
    return;
  }

  if (doc.containsKey("schedules")) {
    schedules.clear();
    JsonArray scheds = doc["schedules"].as<JsonArray>();
    for (JsonObject sched : scheds) {
      Schedule s;
      s.id = sched["id"] | (int)millis();
      s.relayNumber = sched["relayNumber"];
      s.onHour = sched["onHour"];
      s.onMinute = sched["onMinute"];
      s.offHour = sched["offHour"];
      s.offMinute = sched["offMinute"];
      JsonArray days = sched["daysOfWeek"].as<JsonArray>();
      for (int i = 0; i < 7 && i < (int)days.size(); i++) {
        s.daysOfWeek[i] = days[i];
      }
      s.enabled = sched["enabled"];
      schedules.push_back(s);
    }
    saveSchedulesToEEPROM();
  }

  if (doc.containsKey("sensorCalibration")) {
    sensorCalibration.internalOffset = doc["sensorCalibration"]["internalOffset"];
    sensorCalibration.externalOffset = doc["sensorCalibration"]["externalOffset"];
    saveCalibrationSettings();
  }

  if (doc.containsKey("displaySchedule")) {
    displaySchedule.magic = 0xDA;
    displaySchedule.onHour = doc["displaySchedule"]["onHour"];
    displaySchedule.onMinute = doc["displaySchedule"]["onMinute"];
    displaySchedule.offHour = doc["displaySchedule"]["offHour"];
    displaySchedule.offMinute = doc["displaySchedule"]["offMinute"];
    displaySchedule.overrideMode = doc["displaySchedule"]["overrideMode"];
    saveDisplaySchedule();
  }

  if (doc.containsKey("emailConfig")) {
    emailConfig.magic = 0xE2;
    emailConfig.enabled = doc["emailConfig"]["enabled"];
    strlcpy(emailConfig.senderAccount, doc["emailConfig"]["senderAccount"] | "", sizeof(emailConfig.senderAccount));
    strlcpy(emailConfig.senderPassword, doc["emailConfig"]["senderPassword"] | "", sizeof(emailConfig.senderPassword));
    strlcpy(emailConfig.recipient, doc["emailConfig"]["recipient"] | "", sizeof(emailConfig.recipient));
    saveEmailConfig();
  }

  if (doc.containsKey("dockerConfig")) {
    dockerConfig.magic = 0xD1;
    dockerConfig.enabled = doc["dockerConfig"]["enabled"];
    saveDockerConfig();
  }

  if (doc.containsKey("authConfig")) {
    authConfig.magic = 0xA1;
    strlcpy(authConfig.username, doc["authConfig"]["username"] | "Admin", sizeof(authConfig.username));
    strlcpy(authConfig.password, doc["authConfig"]["password"] | "Admin", sizeof(authConfig.password));
    saveAuthConfig();
  }

  if (doc.containsKey("wifiConfig")) {
    wifiConfig.magic = 0xA1;
    strlcpy(wifiConfig.ssid, doc["wifiConfig"]["ssid"] | "", sizeof(wifiConfig.ssid));
    strlcpy(wifiConfig.password, doc["wifiConfig"]["password"] | "", sizeof(wifiConfig.password));
    strlcpy(wifiConfig.apSsid, doc["wifiConfig"]["apSsid"] | "", sizeof(wifiConfig.apSsid));
    strlcpy(wifiConfig.apPassword, doc["wifiConfig"]["apPassword"] | "", sizeof(wifiConfig.apPassword));
    saveWifiConfig();
  }

  if (doc.containsKey("themeConfig")) {
    themeConfig.magic = 0xDC;
    themeConfig.isDarkMode = doc["themeConfig"]["isDarkMode"];
    saveThemeConfig();
  }

  if (doc.containsKey("ntpConfig")) {
    ntpConfig.magic = 0xA2;
    strlcpy(ntpConfig.server, doc["ntpConfig"]["server"] | fallbackNtpServer, sizeof(ntpConfig.server));
    saveNtpConfig();
  }

  if (doc.containsKey("autoRebootConfig")) {
    autoRebootConfig.magic = 0xA2;
    autoRebootConfig.enabled = doc["autoRebootConfig"]["enabled"];
    autoRebootConfig.hour = doc["autoRebootConfig"]["hour"];
    autoRebootConfig.minute = doc["autoRebootConfig"]["minute"];
    JsonArray arDays = doc["autoRebootConfig"]["days"].as<JsonArray>();
    for (int i = 0; i < 7 && i < (int)arDays.size(); i++) {
      autoRebootConfig.days[i] = arDays[i];
    }
    saveAutoRebootConfig();
  }

  if (doc.containsKey("allowedIPs")) {
    allowedIPs.clear();
    JsonArray array = doc["allowedIPs"].as<JsonArray>();
    for (JsonObject obj : array) {
      if (allowedIPs.size() >= MAX_ALLOWED_IPS) break;
      AllowedIP allowedIp;
      strlcpy(allowedIp.ip, obj["ip"] | "", sizeof(allowedIp.ip));
      strlcpy(allowedIp.note, obj["note"] | "", sizeof(allowedIp.note));
      allowedIPs.push_back(allowedIp);
    }
    saveIpAllowlistToEEPROM();
  }

  storeLogEntry("Configuration completely restored from backup");
  server.send(200, "application/json", "{\"status\":\"success\"}");
  delay(1000);
  bootCrashCount = 0;
  ESP.restart();
}

void handleTime() {
  if (!sysState.validTimeSync) {
    server.sendHeader("Connection", "close");
    server.send(503, "text/plain", "Time not synced");
    return;
  }

  struct tm t;
  if (!getRTCTime(&t)) {
    server.sendHeader("Connection", "close");
    server.send(503, "text/plain", !sysState.rtcAvailable ? "RTC unavailable: DS1307 not found" : "RTC read failed");
    return;
  }

  const char* daysOfWeek[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
  char res[96];
  snprintf(res, sizeof(res), "%02d:%02d:%02d %s %02d/%02d/%04d",
           t.tm_hour, t.tm_min, t.tm_sec, daysOfWeek[t.tm_wday],
           t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);

  server.sendHeader("Connection", "close");
  server.send(200, "text/plain", res);
}

void handleSyncTime() {
  if (server.hasArg("timestamp")) {
    long timestamp = server.arg("timestamp").toInt();
    if (timestamp > 0) {
      struct timeval tv;
      tv.tv_sec = (time_t)(timestamp - gmtOffset_sec);
      tv.tv_usec = 0;
      settimeofday(&tv, nullptr);
      configTime(gmtOffset_sec, daylightOffset_sec, "");

      if (sysState.rtcAvailable) {
        if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
          rtc.adjust(DateTime((uint32_t)timestamp));
          xSemaphoreGive(i2cMutex);
        }
      }

      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.validTimeSync = true;
        sysState.activeErrors &= ~ERR_NTP;
        sysState.acknowledgedErrors &= ~ERR_NTP;
        xSemaphoreGive(stateMutex);
      }

      storeLogEntry("Time manually synced — internal RTC and DS1307 updated");
      server.send(200, "application/json", "{\"status\":\"success\"}");
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid or missing timestamp\"}");
}

void handleSyncNTP() {
  attemptTimeSync();
  if (!(sysState.activeErrors & ERR_NTP) && !(sysState.acknowledgedErrors & ERR_NTP)) {
    server.send(200, "application/json", "{\"status\":\"success\"}");
  } else {
    server.send(500, "application/json", "{\"error\":\"Failed to sync with NTP server\"}");
  }
}

void handleGetSchedules() {
  String json;
  json.reserve(schedules.size() * 160 + 10);
  json = "[";
  for (size_t i = 0; i < schedules.size(); i++) {
    if (i > 0) json += ",";
    const Schedule& s = schedules[i];
    char buf[180];
    snprintf(buf, sizeof(buf),
             "{\"id\":%u,\"relay\":%d,\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,\"enabled\":%s,\"daysOfWeek\":[%s,%s,%s,%s,%s,%s,%s]}",
             (unsigned int)i, s.relayNumber, s.onHour, s.onMinute, s.offHour, s.offMinute,
             s.enabled ? "true" : "false",
             s.daysOfWeek[0] ? "true" : "false", s.daysOfWeek[1] ? "true" : "false",
             s.daysOfWeek[2] ? "true" : "false", s.daysOfWeek[3] ? "true" : "false",
             s.daysOfWeek[4] ? "true" : "false", s.daysOfWeek[5] ? "true" : "false",
             s.daysOfWeek[6] ? "true" : "false");
    json += buf;
  }
  json += "]";
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", json);
}

void handleAddSchedule() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error) {
      if (!doc.containsKey("relay") || !doc.containsKey("onTime") || !doc.containsKey("offTime") || doc["relay"].isNull() || doc["onTime"].isNull() || doc["offTime"].isNull()) {
        server.send(400, "application/json", "{\"error\":\"Missing relay, onTime, or offTime\"}");
        storeLogEntry("Add Schedule failed: Missing fields.");
        return;
      }

      Schedule newSchedule;
      newSchedule.id = schedules.size();
      newSchedule.relayNumber = doc["relay"].as<int>();
      const char* onTime = doc["onTime"];
      const char* offTime = doc["offTime"];

      if (strlen(onTime) < 5 || strlen(offTime) < 5) {
        server.send(400, "application/json", "{\"error\":\"Invalid time format\"}");
        storeLogEntry("Add Schedule failed: Invalid time format.");
        return;
      }

      newSchedule.onHour = (onTime[0] - '0') * 10 + (onTime[1] - '0');
      newSchedule.onMinute = (onTime[3] - '0') * 10 + (onTime[4] - '0');
      newSchedule.offHour = (offTime[0] - '0') * 10 + (offTime[1] - '0');
      newSchedule.offMinute = (offTime[3] - '0') * 10 + (offTime[4] - '0');
      newSchedule.enabled = true;

      for (int i = 0; i < 7; i++) {
        newSchedule.daysOfWeek[i] = doc["days"][i] | false;
      }

      bool conflict = false;
      for (const Schedule& existing : schedules) {
        if (existing.relayNumber == newSchedule.relayNumber && existing.enabled) {
          bool shareDay = false;
          for (int i = 0; i < 7; i++) {
            if (newSchedule.daysOfWeek[i] && existing.daysOfWeek[i]) {
              shareDay = true;
              break;
            }
          }
          if (!shareDay) continue;

          int existingStart = existing.onHour * 60 + existing.onMinute;
          int existingEnd = existing.offHour * 60 + existing.offMinute;
          int newStart = newSchedule.onHour * 60 + newSchedule.onMinute;
          int newEnd = newSchedule.offHour * 60 + newSchedule.offMinute;

          if (existingEnd <= existingStart) existingEnd += 1440;
          if (newEnd <= newStart) newEnd += 1440;

          if ((newStart < existingEnd) && (existingStart < newEnd)) {
            conflict = true;
            break;
          }
        }
      }

      if (conflict) {
        server.send(409, "application/json", "{\"error\":\"Schedule conflict detected\"}");
        char cBuf[64];
        snprintf(cBuf, sizeof(cBuf), "Schedule conflict detected for relay %d", newSchedule.relayNumber);
        storeLogEntry(cBuf);
        return;
      }

      schedules.push_back(newSchedule);
      saveSchedulesToEEPROM();
      server.send(200, "application/json", "{\"status\":\"success\"}");
      requestWsBroadcast();
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleEditSchedule() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error) {
      if (!doc.containsKey("id") || !doc.containsKey("relay") || !doc.containsKey("onTime") || !doc.containsKey("offTime")) {
        server.send(400, "application/json", "{\"error\":\"Missing fields\"}");
        return;
      }

      int id = doc["id"].as<int>();
      if (id < 0 || id >= (int)schedules.size()) {
        server.send(400, "application/json", "{\"error\":\"Invalid schedule ID\"}");
        return;
      }

      Schedule updatedSchedule;
      updatedSchedule.id = id;
      updatedSchedule.relayNumber = doc["relay"].as<int>();
      const char* onTime = doc["onTime"];
      const char* offTime = doc["offTime"];

      if (strlen(onTime) < 5 || strlen(offTime) < 5) {
        server.send(400, "application/json", "{\"error\":\"Invalid time format\"}");
        return;
      }

      updatedSchedule.onHour = (onTime[0] - '0') * 10 + (onTime[1] - '0');
      updatedSchedule.onMinute = (onTime[3] - '0') * 10 + (onTime[4] - '0');
      updatedSchedule.offHour = (offTime[0] - '0') * 10 + (offTime[1] - '0');
      updatedSchedule.offMinute = (offTime[3] - '0') * 10 + (offTime[4] - '0');
      updatedSchedule.enabled = schedules[id].enabled;

      for (int i = 0; i < 7; i++) {
        updatedSchedule.daysOfWeek[i] = doc["days"][i] | false;
      }

      bool conflict = false;
      for (size_t i = 0; i < schedules.size(); i++) {
        if ((int)i == id) continue;
        const Schedule& existing = schedules[i];
        if (existing.relayNumber == updatedSchedule.relayNumber && existing.enabled) {
          bool shareDay = false;
          for (int j = 0; j < 7; j++) {
            if (updatedSchedule.daysOfWeek[j] && existing.daysOfWeek[j]) {
              shareDay = true;
              break;
            }
          }
          if (!shareDay) continue;

          int existingStart = existing.onHour * 60 + existing.onMinute;
          int existingEnd = existing.offHour * 60 + existing.offMinute;
          int newStart = updatedSchedule.onHour * 60 + updatedSchedule.onMinute;
          int newEnd = updatedSchedule.offHour * 60 + updatedSchedule.offMinute;

          if (existingEnd <= existingStart) existingEnd += 1440;
          if (newEnd <= newStart) newEnd += 1440;

          if ((newStart < existingEnd) && (existingStart < newEnd)) {
            conflict = true;
            break;
          }
        }
      }

      if (conflict) {
        server.send(409, "application/json", "{\"error\":\"Schedule conflict detected\"}");
        return;
      }

      schedules[id] = updatedSchedule;
      saveSchedulesToEEPROM();
      server.send(200, "application/json", "{\"status\":\"success\"}");
      requestWsBroadcast();
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleDeleteSchedule() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    if (id >= 0 && id < (int)schedules.size()) {
      schedules.erase(schedules.begin() + id);
      saveSchedulesToEEPROM();
      storeLogEntry("Schedule deleted successfully");
      server.send(200, "application/json", "{\"status\":\"success\"}");
      requestWsBroadcast();
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid schedule ID\"}");
}

void handleUpdateSchedule() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error) {
      int id = doc["id"];
      bool enabled = doc["enabled"];
      if (id >= 0 && id < (int)schedules.size()) {
        schedules[id].enabled = enabled;
        saveSchedulesToEEPROM();
        char buf[64];
        snprintf(buf, sizeof(buf), "Schedule ID %d %s", id, enabled ? "activated." : "deactivated.");
        storeLogEntry(buf);
        server.send(200, "application/json", "{\"status\":\"success\"}");
        requestWsBroadcast();
        return;
      }
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleRelayStatus() {
  SystemState s;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    s = sysState;
    xSemaphoreGive(stateMutex);
  } else {
    server.send(503, "application/json", "{\"error\":\"System busy\"}");
    return;
  }

  long timeRemaining = 0;
  if (s.feedingModeActive) {
    unsigned long now = millis();
    if (s.feedingModeEndTime > now) {
      timeRemaining = (long)((s.feedingModeEndTime - now) / 1000UL);
    }
  }

  char json[256];
  snprintf(json, sizeof(json),
           "{\"1\":%s,\"2\":%s,\"3\":%s,"
           "\"temperature\":%.1f,"
           "\"feedingModeActive\":%s,\"feedingModeTimeRemaining\":%ld,"
           "\"externalTemperature\":%.1f,\"externalHumidity\":%.1f}",
           (s.relay1State || s.overrideRelay1) ? "true" : "false",
           (s.relay2State || s.overrideRelay2) ? "true" : "false",
           (s.relay3State || s.overrideRelay1) ? "true" : "false",
           s.waterTemp,
           s.feedingModeActive ? "true" : "false",
           timeRemaining,
           s.externalTemp, s.externalHumidity);

  server.sendHeader("Connection", "close");
  server.send(200, "application/json", json);
}

void handleClearError() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error && doc.containsKey("error_id")) {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (doc["error_id"].is<String>() && doc["error_id"].as<String>() == "all") {
          sysState.acknowledgedErrors |= sysState.activeErrors;
          sysState.activeErrors = 0;
        } else {
          uint16_t err_id = doc["error_id"].as<uint16_t>();
          sysState.acknowledgedErrors |= err_id;
          sysState.activeErrors &= ~err_id;
        }
        xSemaphoreGive(stateMutex);
      }
      requestOledUpdate();
      server.send(200, "application/json", "{\"status\":\"success\"}");
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleApiClearError() {
  if (apiServer.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, apiServer.arg("plain"));
    if (!error && doc.containsKey("error_id")) {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (doc["error_id"].is<String>() && doc["error_id"].as<String>() == "all") {
          sysState.acknowledgedErrors |= sysState.activeErrors;
          sysState.activeErrors = 0;
        } else {
          uint16_t err_id = doc["error_id"].as<uint16_t>();
          sysState.acknowledgedErrors |= err_id;
          sysState.activeErrors &= ~err_id;
        }
        xSemaphoreGive(stateMutex);
      }
      requestOledUpdate();
      apiServer.send(200, "application/json", "{\"status\":\"success\"}");
      return;
    }
  }
  apiServer.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleGetErrorStatus() {
  uint16_t active, ack;
  bool synced;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    active = sysState.activeErrors;
    ack = sysState.acknowledgedErrors;
    synced = sysState.validTimeSync;
    xSemaphoreGive(stateMutex);
  } else {
    active = ack = 0;
    synced = false;
  }

  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"activeErrors\":%u,\"acknowledgedErrors\":%u,\"time_synced\":%s}",
           active, ack, synced ? "true" : "false");

  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleOneClickLight() {
  bool on = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    on = sysState.relay2State || sysState.overrideRelay2;
    xSemaphoreGive(stateMutex);
  }

  if (on) {
    // Quick hardware pulse
    digitalWrite(relay2, HIGH);
    delay(100);
    digitalWrite(relay2, LOW);
    server.send(200, "application/json", "{\"status\":\"success\"}");
    storeLogEntry("Light Colour changed via button.");
  } else {
    server.send(403, "application/json", "{\"error\":\"Light is off\"}");
    storeLogEntry("Colour Change failed: Light is off.");
  }
}

void handleGetTemporarySchedules() {
  String json;
  json.reserve(temporarySchedules.size() * 160 + 10);
  json = "[";
  for (size_t i = 0; i < temporarySchedules.size(); i++) {
    if (i > 0) json += ",";
    const TemporarySchedule& s = temporarySchedules[i];
    char buf[160];
    snprintf(buf, sizeof(buf),
             "{\"id\":%d,\"relay\":%d,\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,"
             "\"hasOnTime\":%s,\"hasOffTime\":%s,\"enabled\":%s}",
             s.id, s.relayNumber, s.onHour, s.onMinute, s.offHour, s.offMinute,
             s.hasOnTime ? "true" : "false", s.hasOffTime ? "true" : "false",
             s.enabled ? "true" : "false");
    json += buf;
  }
  json += "]";
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", json);
}

void handleAddTemporarySchedule() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error) {
      if (!doc.containsKey("relay") || doc["relay"].isNull()) {
        server.send(400, "application/json", "{\"error\":\"Missing relay\"}");
        return;
      }

      int relayNumber = doc["relay"].as<int>();
      int existingCount = 0;
      for (const auto& s : temporarySchedules) {
        if (s.relayNumber == relayNumber) existingCount++;
      }
      if (existingCount >= 2) {
        server.send(400, "application/json", "{\"error\":\"Each relay can have a maximum of 2 temporary schedules\"}");
        return;
      }

      TemporarySchedule newSchedule;
      newSchedule.id = tempScheduleIdCounter++;
      newSchedule.relayNumber = relayNumber;
      newSchedule.enabled = true;
      newSchedule.onFired = false;
      newSchedule.offFired = false;

      if (doc.containsKey("onTime") && !doc["onTime"].isNull()) {
        const char* onTime = doc["onTime"];
        if (strlen(onTime) >= 5) {
          newSchedule.onHour = (onTime[0] - '0') * 10 + (onTime[1] - '0');
          newSchedule.onMinute = (onTime[3] - '0') * 10 + (onTime[4] - '0');
          newSchedule.hasOnTime = true;
        } else newSchedule.hasOnTime = false;
      } else newSchedule.hasOnTime = false;

      if (doc.containsKey("offTime") && !doc["offTime"].isNull()) {
        const char* offTime = doc["offTime"];
        if (strlen(offTime) >= 5) {
          newSchedule.offHour = (offTime[0] - '0') * 10 + (offTime[1] - '0');
          newSchedule.offMinute = (offTime[3] - '0') * 10 + (offTime[4] - '0');
          newSchedule.hasOffTime = true;
        } else newSchedule.hasOffTime = false;
      } else newSchedule.hasOffTime = false;

      if (!newSchedule.hasOnTime && !newSchedule.hasOffTime) {
        server.send(400, "application/json", "{\"error\":\"Must provide at least start time or end time\"}");
        return;
      }

      temporarySchedules.push_back(newSchedule);
      char ret[64];
      snprintf(ret, sizeof(ret), "{\"status\":\"success\",\"id\":%d}", newSchedule.id);
      server.send(200, "application/json", ret);

      char logMsg[96];
      snprintf(logMsg, sizeof(logMsg), "Temporary schedule added for relay %d", newSchedule.relayNumber);
      storeLogEntry(logMsg);
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleDeleteTemporarySchedule() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    for (auto it = temporarySchedules.begin(); it != temporarySchedules.end(); ++it) {
      if (it->id == id) {
        temporarySchedules.erase(it);
        storeLogEntry("Temporary schedule deleted successfully");
        server.send(200, "application/json", "{\"status\":\"success\"}");
        return;
      }
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid schedule ID\"}");
}

void handleGetCalibrationSettings() {
  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"internalOffset\":%.2f,\"externalOffset\":%.2f,\"externalHumidityOffset\":%.2f}",
           sensorCalibration.internalOffset, sensorCalibration.externalOffset, sensorCalibration.externalHumidityOffset);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleSaveCalibrationSettings() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error) {
      float intOff = doc["internalOffset"];
      float extOff = doc["externalOffset"];
      float humOff = doc.containsKey("externalHumidityOffset") ? (float)doc["externalHumidityOffset"] : 0.0f;

      if (intOff >= -10.0f && intOff <= 10.0f && extOff >= -10.0f && extOff <= 10.0f && humOff >= -100.0f && humOff <= 100.0f) {
        sensorCalibration.internalOffset = intOff;
        sensorCalibration.externalOffset = extOff;
        sensorCalibration.externalHumidityOffset = humOff;
        saveCalibrationSettings();
        server.send(200, "application/json", "{\"status\":\"success\"}");
        char lBuf[96];
        snprintf(lBuf, sizeof(lBuf), "Sensor calibration updated: Int=%.2f, Ext=%.2f, Hum=%.2f", intOff, extOff, humOff);
        storeLogEntry(lBuf);
        return;
      } else {
        server.send(400, "application/json", "{\"error\":\"Calibration offsets must be between -10°C and +10°C\"}");
        return;
      }
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleGetRawTemperatureData() {
  float intRaw, extRaw, humRaw;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    intRaw = sysState.internalRaw;
    extRaw = sysState.externalRaw;
    humRaw = sysState.externalHumRaw;
    xSemaphoreGive(stateMutex);
  } else {
    intRaw = extRaw = humRaw = 0.0f;
  }

  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"internalRaw\":%.2f,\"externalRaw\":%.2f,\"externalHumRaw\":%.2f}",
           intRaw, extRaw, humRaw);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleDisplayCtrlPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", displayCtrlPage);
}

void handleGetDisplaySchedule() {
  if (!checkAuthentication()) return;
  char buf[160];
  snprintf(buf, sizeof(buf),
           "{\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,\"overrideMode\":%u,\"enabled\":%s,\"displayOn\":%s}",
           displaySchedule.onHour, displaySchedule.onMinute, displaySchedule.offHour, displaySchedule.offMinute,
           displaySchedule.overrideMode, displaySchedule.enabled ? "true" : "false",
           sysState.oledPhysicalState ? "true" : "false");
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleSaveDisplaySchedule() {
  if (!checkAuthentication()) return;
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"No body\"}");
    return;
  }

  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) {
    server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
    return;
  }

  if (doc.containsKey("overrideMode")) {
    int om = doc["overrideMode"].as<int>();
    if (om < 0 || om > 2) {
      server.send(400, "application/json", "{\"error\":\"overrideMode must be 0, 1 or 2\"}");
      return;
    }
    displaySchedule.overrideMode = (uint8_t)om;
    if (om == 0) displaySchedule.enabled = true;
    saveDisplaySchedule();
    applyOledSchedule();
    server.send(200, "application/json", "{\"status\":\"success\"}");
    char obuf[64];
    snprintf(obuf, sizeof(obuf), "Display override mode set to %d", om);
    storeLogEntry(obuf);
    return;
  }

  int onH = doc["onHour"] | displaySchedule.onHour;
  int onM = doc["onMinute"] | displaySchedule.onMinute;
  int offH = doc["offHour"] | displaySchedule.offHour;
  int offM = doc["offMinute"] | displaySchedule.offMinute;
  bool en = doc.containsKey("enabled") ? doc["enabled"].as<bool>() : displaySchedule.enabled;

  if (onH < 0 || onH > 23 || onM < 0 || onM > 59 || offH < 0 || offH > 23 || offM < 0 || offM > 59) {
    server.send(400, "application/json", "{\"error\":\"Time values out of range\"}");
    return;
  }

  displaySchedule.onHour = onH;
  displaySchedule.onMinute = onM;
  displaySchedule.offHour = offH;
  displaySchedule.offMinute = offM;
  displaySchedule.enabled = en;
  saveDisplaySchedule();
  applyOledSchedule();
  server.send(200, "application/json", "{\"status\":\"success\"}");
  storeLogEntry("Display schedule updated");
}

void handleEmailConfigPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", emailConfigPage);
}

void handleGetEmailConfig() {
  JsonDocument doc;
  doc["enabled"] = emailConfig.enabled;
  doc["senderAccount"] = emailConfig.senderAccount;
  doc["senderPassword"] = emailConfig.senderPassword;
  doc["recipient"] = emailConfig.recipient;
  String response;
  serializeJson(doc, response);
  server.send(200, "application/json", response);
}

void handleSaveEmailConfig() {
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Body not received\"}");
    return;
  }
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error) {
    server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
    return;
  }

  emailConfig.enabled = doc["enabled"] | true;
  strlcpy(emailConfig.senderAccount, doc["senderAccount"] | "", sizeof(emailConfig.senderAccount));
  strlcpy(emailConfig.senderPassword, doc["senderPassword"] | "", sizeof(emailConfig.senderPassword));
  strlcpy(emailConfig.recipient, doc["recipient"] | "", sizeof(emailConfig.recipient));
  saveEmailConfig();
  server.send(200, "application/json", "{\"success\":true}");
}

void handleDockerConfigPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", dockerConfigPage);
}

void handleGetDockerConfig() {
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"enabled\":%s}", dockerConfig.enabled ? "true" : "false");
  server.send(200, "application/json", buf);
}

void handleSaveDockerConfig() {
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Body not received\"}");
    return;
  }
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error) {
    server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
    return;
  }
  dockerConfig.enabled = doc["enabled"] | true;
  saveDockerConfig();
  server.send(200, "application/json", "{\"success\":true}");
}

void handleThemeJS() {
  char buf[96];
  snprintf(buf, sizeof(buf), "document.documentElement.setAttribute('data-theme', '%s');",
           themeConfig.isDarkMode ? "dark" : "light");
  server.sendHeader("Connection", "close");
  server.send(200, "application/javascript", buf);
}

void handleGetThemeConfig() {
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"isDarkMode\":%s}", themeConfig.isDarkMode ? "true" : "false");
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleSaveThemeConfig() {
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error && doc.containsKey("isDarkMode")) {
      themeConfig.isDarkMode = doc["isDarkMode"];
      saveThemeConfig();
      server.send(200, "application/json", "{\"status\":\"success\"}");
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleAutoRebootConfigPage() {
  if (!checkAuthentication()) return;
  server.send_P(200, "text/html", autoRebootPage);
}

void handleGetAutoRebootConfig() {
  if (!checkAuthentication()) return;
  JsonDocument doc;
  doc["enabled"] = autoRebootConfig.enabled;
  doc["hour"] = autoRebootConfig.hour;
  doc["minute"] = autoRebootConfig.minute;
  JsonArray daysArray = doc["days"].to<JsonArray>();
  for (int i = 0; i < 7; i++) {
    daysArray.add(autoRebootConfig.days[i]);
  }
  String response;
  serializeJson(doc, response);
  server.send(200, "application/json", response);
}

void handleSaveAutoRebootConfig() {
  if (!checkAuthentication()) return;
  if (server.hasArg("enabled")) {
    autoRebootConfig.enabled = (server.arg("enabled") == "1");
  }
  if (server.hasArg("hour")) {
    autoRebootConfig.hour = server.arg("hour").toInt();
  }
  if (server.hasArg("minute")) {
    autoRebootConfig.minute = server.arg("minute").toInt();
  }
  for (int i = 0; i < 7; i++) {
    String argName = "day" + String(i);
    if (server.hasArg(argName)) {
      autoRebootConfig.days[i] = (server.arg(argName) == "1");
    }
  }
  saveAutoRebootConfig();
  server.send(200, "application/json", "{\"status\":\"success\"}");
}

void handleAuthConfigPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", authConfigPage);
}

void handleGetAuthConfig() {
  if (!checkAuthentication()) return;
  char buf[128];
  snprintf(buf, sizeof(buf), "{\"username\":\"%s\",\"password\":\"%s\"}", authConfig.username, authConfig.password);
  server.send(200, "application/json", buf);
}

void handleSaveAuthConfig() {
  if (!checkAuthentication()) return;
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error && doc.containsKey("username") && doc.containsKey("password")) {
      const char* un = doc["username"];
      const char* pw = doc["password"];
      if (strlen(un) > 0 && strlen(pw) > 0 && strlen(un) < 32 && strlen(pw) < 32) {
        strlcpy(authConfig.username, un, sizeof(authConfig.username));
        strlcpy(authConfig.password, pw, sizeof(authConfig.password));
        saveAuthConfig();
        server.send(200, "application/json", "{\"success\":true}");
        storeLogEntry("Authentication credentials updated");
        return;
      }
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleGetIpAllowlist() {
  if (!checkAuthentication()) return;
  JsonDocument doc;
  JsonArray array = doc.to<JsonArray>();
  for (const auto& ip : allowedIPs) {
    JsonObject obj = array.add<JsonObject>();
    obj["ip"] = ip.ip;
    obj["note"] = ip.note;
  }
  String output;
  serializeJson(doc, output);
  server.send(200, "application/json", output);
}

void handleSaveIpAllowlist() {
  if (!checkAuthentication()) return;
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error && doc.is<JsonArray>()) {
      allowedIPs.clear();
      JsonArray array = doc.as<JsonArray>();
      for (JsonObject obj : array) {
        if (allowedIPs.size() >= MAX_ALLOWED_IPS) break;
        AllowedIP allowedIp;
        strlcpy(allowedIp.ip, obj["ip"] | "", sizeof(allowedIp.ip));
        strlcpy(allowedIp.note, obj["note"] | "", sizeof(allowedIp.note));
        allowedIPs.push_back(allowedIp);
      }
      saveIpAllowlistToEEPROM();
      server.send(200, "application/json", "{\"success\":true}");
      storeLogEntry("IP Allowlist updated");
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleWifiConfigPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", wifiConfigPage);
}

void handleWifiScan() {
  if (!checkAuthentication()) return;
  int n = WiFi.scanNetworks();
  String json = "[";
  for (int i = 0; i < n; ++i) {
    if (i > 0) json += ",";
    json += "{\"ssid\":\"" + WiFi.SSID(i) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  json += "]";
  server.send(200, "application/json", json);
}

void handleGetWifiConfig() {
  if (!checkAuthentication()) return;
  char buf[160];
  snprintf(buf, sizeof(buf), "{\"ssid\":\"%s\",\"apSsid\":\"%s\"}",
           wifiConfig.ssid,
           strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid);
  server.send(200, "application/json", buf);
}

void handleSaveWifiConfig() {
  if (!checkAuthentication()) return;
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error) {
      bool wifiChanged = false;
      bool apChanged = false;

      if (doc.containsKey("ssid") && doc.containsKey("password")) {
        const char* s = doc["ssid"];
        const char* p = doc["password"];
        if (strcmp(wifiConfig.ssid, s) != 0 || strcmp(wifiConfig.password, p) != 0) {
          strlcpy(wifiConfig.ssid, s, sizeof(wifiConfig.ssid));
          strlcpy(wifiConfig.password, p, sizeof(wifiConfig.password));
          wifiChanged = true;
        }
      }

      if (doc.containsKey("apSsid") && doc.containsKey("apPassword")) {
        const char* as = doc["apSsid"];
        const char* ap = doc["apPassword"];
        if (strcmp(wifiConfig.apSsid, as) != 0 || strcmp(wifiConfig.apPassword, ap) != 0) {
          strlcpy(wifiConfig.apSsid, as, sizeof(wifiConfig.apSsid));
          strlcpy(wifiConfig.apPassword, ap, sizeof(wifiConfig.apPassword));
          apChanged = true;
        }
      }

      saveWifiConfig();
      storeLogEntry("Wi-Fi configuration updated");

      if (wifiChanged && strlen(wifiConfig.ssid) > 0) {
        WiFi.disconnect();
        WiFi.begin(wifiConfig.ssid, wifiConfig.password);
      }

      if (apChanged) {
        const char* curApSsid = strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid;
        const char* curApPw = strlen(wifiConfig.apPassword) > 0 ? wifiConfig.apPassword : fallbackApPassword;
        WiFi.softAP(curApSsid, curApPw);
      }

      server.send(200, "application/json", "{\"success\":true}");
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleGetWifiStatus() {
  if (!checkAuthentication()) return;
  char buf[96];
  if (WiFi.status() == WL_CONNECTED) {
    snprintf(buf, sizeof(buf), "{\"status\":\"connected\",\"ip\":\"%s\"}", WiFi.localIP().toString().c_str());
  } else if (WiFi.status() == WL_NO_SSID_AVAIL || WiFi.status() == WL_CONNECT_FAILED) {
    snprintf(buf, sizeof(buf), "{\"status\":\"failed\"}");
  } else {
    snprintf(buf, sizeof(buf), "{\"status\":\"connecting\"}");
  }
  server.send(200, "application/json", buf);
}

void handleNtpSettingsPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", ntpConfigPage);
}

void handleGetNtpConfig() {
  if (!checkAuthentication()) return;
  char buf[128];
  snprintf(buf, sizeof(buf), "{\"server\":\"%s\"}", ntpConfig.server);
  server.send(200, "application/json", buf);
}

void handleSetNtpConfig() {
  if (!checkAuthentication()) return;
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Body not received\"}");
    return;
  }

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error || !doc.containsKey("server")) {
    server.send(400, "application/json", "{\"error\":\"Missing server parameter\"}");
    return;
  }

  strlcpy(ntpConfig.server, doc["server"], sizeof(ntpConfig.server));
  saveNtpConfig();

  configTime(gmtOffset_sec, daylightOffset_sec, ntpConfig.server);
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 10000)) {
    if (sysState.rtcAvailable) {
      if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        rtc.adjust(DateTime(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                            timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec));
        xSemaphoreGive(i2cMutex);
      }
    }
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.validTimeSync = true;
      sysState.validDateSync = true;
      sysState.activeErrors &= ~ERR_NTP;
      sysState.acknowledgedErrors &= ~ERR_NTP;
      xSemaphoreGive(stateMutex);
    }
    server.send(200, "application/json", "{\"success\":true}");
  } else {
    server.send(200, "application/json", "{\"success\":false,\"error\":\"Failed to sync time\"}");
  }
}

bool testNtpServerPing(const char* ntpServerName) {
  WiFiUDP udp;
  if (!udp.begin(2390)) return false;

  byte packetBuffer[48];
  memset(packetBuffer, 0, 48);
  packetBuffer[0] = 0b11100011;
  packetBuffer[1] = 0;
  packetBuffer[2] = 6;
  packetBuffer[3] = 0xEC;
  packetBuffer[12] = 49;
  packetBuffer[13] = 0x4E;
  packetBuffer[14] = 49;
  packetBuffer[15] = 52;

  if (udp.beginPacket(ntpServerName, 123) == 0) {
    udp.stop();
    return false;
  }
  udp.write(packetBuffer, 48);
  udp.endPacket();

  unsigned long startMs = millis();
  while (millis() - startMs < 3000) {
    resetWatchdog();
    int size = udp.parsePacket();
    if (size >= 48) {
      udp.stop();
      return true;
    }
    delay(10);
  }
  udp.stop();
  return false;
}

void handleTestNtp() {
  if (!checkAuthentication()) return;
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Body not received\"}");
    return;
  }

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error || !doc.containsKey("server")) {
    server.send(400, "application/json", "{\"error\":\"Missing server parameter\"}");
    return;
  }

  if (testNtpServerPing(doc["server"])) {
    server.send(200, "application/json", "{\"success\":true}");
  } else {
    server.send(200, "application/json", "{\"success\":false,\"error\":\"Failed to reach NTP server\"}");
  }
}

void handleOtaPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", otaPage);
}

void handleOtaStatus() {
  if (!checkAuthentication()) return;
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"pendingUpdate\":%s}", sysState.pendingScheduledUpdate ? "true" : "false");
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleRollback() {
  if (!checkAuthentication()) return;
  if (Update.canRollBack()) {
    if (Update.rollBack()) {
      sysState.pendingScheduledUpdate = false;
      storeLogEntry("Firmware Rollback Successful");
      server.send(200, "text/plain", "OK");
      delay(500);
      bootCrashCount = 0;
      ESP.restart();
    } else {
      storeLogEntry("Firmware Rollback Failed");
      server.send(500, "text/plain", "Rollback failed");
    }
  } else {
    server.send(400, "text/plain", "No previous firmware available to rollback");
  }
}

void handleReboot() {
  if (!checkAuthentication()) return;
  storeLogEntry("System reboot initiated by user");
  server.send(200, "application/json", "{\"status\":\"success\"}");
  flushLogsToFs();
  delay(500);
  bootCrashCount = 0;
  ESP.restart();
}

void handleFactoryReset() {
  if (!checkAuthentication()) return;
  storeLogEntry("System factory reset initiated by user");
  for (int i = 0; i < EEPROM_SIZE; i++) {
    EEPROM.write(i, 0);
  }
  EEPROM.commit();
  server.send(200, "application/json", "{\"status\":\"success\"}");
  delay(500);
  bootCrashCount = 0;
  ESP.restart();
}

// --- Collector API Handlers (Port 82) ---
void handleApiPing() {
  if (!dockerConfig.enabled) {
    apiServer.sendHeader("Connection", "close");
    apiServer.send(403, "application/json", "{\"error\":\"Docker integration disabled\"}");
    return;
  }
  apiServer.sendHeader("Connection", "close");
  apiServer.send(200, "application/json", "{\"status\":\"ok\"}");
}

void handleApiStatus() {
  if (!dockerConfig.enabled) {
    apiServer.sendHeader("Connection", "close");
    apiServer.send(403, "application/json", "{\"error\":\"Docker integration disabled\"}");
    return;
  }

  SystemState s;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    s = sysState;
    xSemaphoreGive(stateMutex);
  } else {
    apiServer.send(503, "application/json", "{\"error\":\"System busy\"}");
    return;
  }

  char tsBuf[32] = "null";
  struct tm t;
  if (getRTCTime(&t)) {
    snprintf(tsBuf, sizeof(tsBuf), "\"%02d/%02d/%04d %02d:%02d:%02d\"",
             t.tm_mday, t.tm_mon + 1, t.tm_year + 1900,
             t.tm_hour, t.tm_min, t.tm_sec);
  }

  char json[384];
  snprintf(json, sizeof(json),
           "{\"internal_c\":%.2f,\"external_c\":%.2f,\"external_hum\":%.2f,"
           "\"relay1\":%s,\"relay2\":%s,\"relay3\":%s,"
           "\"override1\":%s,\"override2\":%s,"
           "\"active_errors\":%u,\"acknowledged_errors\":%u,"
           "\"time_synced\":%s,\"timestamp\":%s}",
           s.waterTemp, s.externalTemp, s.externalHumidity,
           (s.relay1State || s.overrideRelay1) ? "true" : "false",
           (s.relay2State || s.overrideRelay2) ? "true" : "false",
           (s.relay3State || s.overrideRelay1) ? "true" : "false",
           s.overrideRelay1 ? "true" : "false",
           s.overrideRelay2 ? "true" : "false",
           s.activeErrors, s.acknowledgedErrors,
           s.validTimeSync ? "true" : "false",
           tsBuf);

  apiServer.sendHeader("Connection", "close");
  apiServer.send(200, "application/json", json);
}

void handleApiLogs() {
  if (!dockerConfig.enabled) {
    apiServer.sendHeader("Connection", "close");
    apiServer.send(403, "application/json", "{\"error\":\"Docker integration disabled\"}");
    return;
  }
  streamLogsJson(apiServer);
}

// --- Setup ---
void setup() {
  // Crash loop rollback protection
  if (bootCrashMagic != 0xAA55AA55) {
    bootCrashMagic = 0xAA55AA55;
    bootCrashCount = 0;
  } else {
    bootCrashCount++;
    if (bootCrashCount >= 3) {
      if (Update.canRollBack()) {
        Update.rollBack();
        bootCrashCount = 0;
        ESP.restart();
      }
    }
  }

  // Disable brownout detector safely to prevent momentary I2C drop reboot
  CLEAR_PERI_REG_MASK(RTC_CNTL_BROWN_OUT_REG, RTC_CNTL_BROWN_OUT_ENA);

  // Initialize FreeRTOS Task Watchdog (15s timeout)
  const esp_task_wdt_config_t wdt_config = {
    .timeout_ms = 15000,
    .idle_core_mask = (1 << portNUM_PROCESSORS) - 1,
    .trigger_panic = true
  };
  esp_err_t wdt_err = esp_task_wdt_reconfigure(&wdt_config);
  if (wdt_err != ESP_OK) {
    esp_task_wdt_deinit();
    esp_task_wdt_init(&wdt_config);
  }
  esp_task_wdt_add(NULL);

  // Initialize GPIO Relays (Active LOW: HIGH = OFF)
  pinMode(relay1, OUTPUT);
  pinMode(relay2, OUTPUT);
  pinMode(relay3, OUTPUT);
  pinMode(relay4, OUTPUT);
  digitalWrite(relay1, HIGH);
  digitalWrite(relay2, HIGH);
  digitalWrite(relay3, HIGH);
  digitalWrite(relay4, HIGH);

  // Physical Switches & Error LED
  pinMode(switch1Pin, INPUT_PULLUP);
  pinMode(switch2Pin, INPUT_PULLUP);
  errorLED.begin();
  errorLED.show();

  // Create Mutexes
  stateMutex = xSemaphoreCreateMutex();
  i2cMutex = xSemaphoreCreateMutex();
  sensorMutex = xSemaphoreCreateMutex();
  logMutex = xSemaphoreCreateMutex();
  littleFsMutex = xSemaphoreCreateMutex();

  // EEPROM & Settings
  EEPROM.begin(EEPROM_SIZE);
  loadWifiConfig();
  loadNtpConfig();
  loadAutoRebootConfig();
  loadSchedulesFromEEPROM();
  loadIpAllowlistFromEEPROM();
  loadCalibrationSettings();
  loadDisplaySchedule();
  loadEmailConfig();
  loadDockerConfig();
  loadThemeConfig();
  loadAuthConfig();

  schedules.reserve(MAX_SCHEDULES);
  temporarySchedules.reserve(6);

  // Mount LittleFS
  if (!LittleFS.begin(true)) {
    sysState.spiffsInitialized = false;
  } else {
    sysState.spiffsInitialized = true;
    loadLogsFromFs();
  }

  // Wi-Fi AP + STA setup
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  const char* currentApSsid = strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid;
  const char* currentApPassword = strlen(wifiConfig.apPassword) > 0 ? wifiConfig.apPassword : fallbackApPassword;
  WiFi.softAP(currentApSsid, currentApPassword);
  sysState.isApActive = true;
  dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());
  storeLogEntry(String("AP started: ") + currentApSsid);

  if (wifiConfig.magic == 0xA1 && strlen(wifiConfig.ssid) > 0) {
    WiFi.begin(wifiConfig.ssid, wifiConfig.password);
    unsigned long wifiStartTime = millis();
    while (millis() - wifiStartTime < 20000) {
      resetWatchdog();
      if (WiFi.status() == WL_CONNECTED) {
        storeLogEntry("Connected to WiFi");
        attemptTimeSync();
        break;
      }
      delay(500);
    }
    if (WiFi.status() != WL_CONNECTED) {
      storeLogEntry("WiFi connection failed.");
      sysState.activeErrors |= ERR_WIFI;
    }
  } else {
    storeLogEntry("No WiFi config found. Starting AP mode only.");
  }

  // Sensors Setup
  sensors.begin();
  sensors.setWaitForConversion(false);
  externalSensors.begin();
  tempTemperature();

  // I2C Bus Clean & Init
  pinMode(OLED_SDA, INPUT_PULLUP);
  pinMode(OLED_SCL, OUTPUT);
  for (int i = 0; i < 9; i++) {
    digitalWrite(OLED_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(OLED_SCL, HIGH);
    delayMicroseconds(5);
  }
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setTimeOut(100);
  Wire.setClock(100000);  // 100 kHz standard mode

  // OLED Init
  if (!display.begin(0x3C, true)) {
    storeLogEntry("OLED init failed");
  } else {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    updateOLED(true);
  }

  // DS1307 External RTC Init
  resetWatchdog();
  if (!rtc.begin(&Wire)) {
    storeLogEntry("DS1307 RTC not found! Check I2C wiring.");
    sysState.activeErrors |= ERR_RTC;
    sysState.rtcAvailable = false;
  } else {
    sysState.rtcAvailable = true;
    if (rtc.isrunning()) {
      DateTime now = rtc.now();
      if (now.year() >= 2000) {
        struct timeval tv;
        tv.tv_sec = (time_t)(now.unixtime() - gmtOffset_sec);
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
        configTime(gmtOffset_sec, daylightOffset_sec, "");

        sysState.validTimeSync = true;
        sysState.validDateSync = true;
        char buf[64];
        snprintf(buf, sizeof(buf), "Time loaded from DS1307: %02d/%02d/%04d %02d:%02d:%02d",
                 now.day(), now.month(), now.year(), now.hour(), now.minute(), now.second());
        storeLogEntry(buf);
      } else {
        storeLogEntry("DS1307 time invalid (year < 2000), awaiting NTP sync.");
      }
    } else {
      storeLogEntry("DS1307 not running (battery dead?), awaiting NTP sync.");
    }
  }

  // Register WebServer routes
  server.on("/", HTTP_GET, handleRoot);
  server.on("/favicon.png", HTTP_GET, handleFavicon);
  server.on("/logs", HTTP_GET, handleLogsPage);
  server.on("/logs/data", HTTP_GET, handleGetLogs);
  server.on("/devicesettings", HTTP_GET, handleDeviceSettingsPage);
  server.on("/tempcontrol", HTTP_GET, handleTempCtrlPage);
  server.on("/tempschedules", HTTP_GET, handleTempSchedulesPage);
  server.on("/mainSchedules", HTTP_GET, handleSchedulesPage);
  server.on("/relay/1", HTTP_ANY, handleRelay1);
  server.on("/relay/2", HTTP_ANY, handleRelay2);
  server.on("/relay/3", HTTP_ANY, handleRelay3);
  server.on("/api/feeding_mode", HTTP_POST, handleFeedingModeToggle);
  server.on("/backuprestore", HTTP_GET, handleBackupRestorePage);
  server.on("/api/backup", HTTP_GET, handleBackup);
  server.on("/api/restore/check", HTTP_POST, handleRestoreCheck);
  server.on("/api/restore", HTTP_POST, handleRestore);
  server.on("/time", HTTP_GET, handleTime);
  server.on("/api/sync_time", HTTP_POST, handleSyncTime);
  server.on("/api/sync_ntp", HTTP_POST, handleSyncNTP);
  server.on("/schedules", HTTP_GET, handleGetSchedules);
  server.on("/schedule/add", HTTP_POST, handleAddSchedule);
  server.on("/schedule/edit", HTTP_POST, handleEditSchedule);
  server.on("/schedule/delete", HTTP_DELETE, handleDeleteSchedule);
  server.on("/schedule/update", HTTP_POST, handleUpdateSchedule);
  server.on("/relay/status", HTTP_GET, handleRelayStatus);
  server.on("/error/clear", HTTP_POST, handleClearError);
  server.on("/error/status", HTTP_GET, handleGetErrorStatus);
  server.on("/relay/oneclick", HTTP_POST, handleOneClickLight);
  server.on("/temp-schedules", HTTP_GET, handleGetTemporarySchedules);
  server.on("/temp-schedule/add", HTTP_POST, handleAddTemporarySchedule);
  server.on("/temp-schedule/delete", HTTP_DELETE, handleDeleteTemporarySchedule);
  server.on("/calibration/settings", HTTP_GET, handleGetCalibrationSettings);
  server.on("/calibration/save", HTTP_POST, handleSaveCalibrationSettings);
  server.on("/temperature/raw", HTTP_GET, handleGetRawTemperatureData);
  server.on("/displayctrl", HTTP_GET, handleDisplayCtrlPage);
  server.on("/display/schedule", HTTP_GET, handleGetDisplaySchedule);
  server.on("/display/schedule/save", HTTP_POST, handleSaveDisplaySchedule);
  server.on("/emailConfig", HTTP_GET, handleEmailConfigPage);
  server.on("/api/emailConfig", HTTP_GET, handleGetEmailConfig);
  server.on("/api/emailConfig", HTTP_POST, handleSaveEmailConfig);
  server.on("/auto_reboot", HTTP_GET, handleAutoRebootConfigPage);
  server.on("/api/auto_reboot", HTTP_GET, handleGetAutoRebootConfig);
  server.on("/api/auto_reboot", HTTP_POST, handleSaveAutoRebootConfig);
  server.on("/dockerConfig", HTTP_GET, handleDockerConfigPage);
  server.on("/api/dockerConfig", HTTP_GET, handleGetDockerConfig);
  server.on("/api/dockerConfig", HTTP_POST, handleSaveDockerConfig);
  server.on("/theme.js", HTTP_GET, handleThemeJS);
  server.on("/api/themeConfig", HTTP_GET, handleGetThemeConfig);
  server.on("/api/themeConfig", HTTP_POST, handleSaveThemeConfig);
  server.on("/authconfig", HTTP_GET, handleAuthConfigPage);
  server.on("/api/authConfig", HTTP_GET, handleGetAuthConfig);
  server.on("/api/authConfig", HTTP_POST, handleSaveAuthConfig);
  server.on("/api/ipAllowlist", HTTP_GET, handleGetIpAllowlist);
  server.on("/api/ipAllowlist", HTTP_POST, handleSaveIpAllowlist);
  server.on("/wifiConfig", HTTP_GET, handleWifiConfigPage);
  server.on("/api/wifi/scan", HTTP_GET, handleWifiScan);
  server.on("/api/wifi/config", HTTP_GET, handleGetWifiConfig);
  server.on("/api/wifi/config", HTTP_POST, handleSaveWifiConfig);
  server.on("/api/wifi/status", HTTP_GET, handleGetWifiStatus);
  server.on("/ntp_settings", HTTP_GET, handleNtpSettingsPage);
  server.on("/api/ntpConfig", HTTP_GET, handleGetNtpConfig);
  server.on("/api/ntpConfig", HTTP_POST, handleSetNtpConfig);
  server.on("/api/testNtp", HTTP_POST, handleTestNtp);
  server.on("/ota", HTTP_GET, handleOtaPage);
  server.on("/api/ota_status", HTTP_GET, handleOtaStatus);
  server.on("/api/rollback", HTTP_POST, handleRollback);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/reset", HTTP_POST, handleFactoryReset);

  server.onNotFound([]() {
    server.send(404, "text/plain", "Not Found");
  });

  // OTA firmware upload
  server.on(
    "/update", HTTP_POST, []() {
      server.sendHeader("Connection", "close");
      server.send(200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
      if (!Update.hasError()) {
        if (server.hasArg("schedule") && server.arg("schedule") == "true") {
          sysState.pendingScheduledUpdate = true;
          storeLogEntry("Firmware update scheduled for midnight");
        } else {
          flushLogsToFs();
          delay(100);
          bootCrashCount = 0;
          ESP.restart();
        }
      }
    },
    []() {
      HTTPUpload& upload = server.upload();
      if (upload.status == UPLOAD_FILE_START) {
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
          char errBuf[64];
          snprintf(errBuf, sizeof(errBuf), "OTA Update Error: %d", Update.getError());
          storeLogEntry(errBuf);
        } else {
          storeLogEntry("OTA Update Started");
        }
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        Update.write(upload.buf, upload.currentSize);
        resetWatchdog();
        yield();
      } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
          char succBuf[64];
          snprintf(succBuf, sizeof(succBuf), "OTA Update Success: %u bytes", (unsigned int)upload.totalSize);
          storeLogEntry(succBuf);
        } else {
          char errBuf[64];
          snprintf(errBuf, sizeof(errBuf), "OTA Update Error: %d", Update.getError());
          storeLogEntry(errBuf);
        }
      }
    });

  server.begin();

  // Collector API server
  apiServer.on("/api/status", HTTP_GET, handleApiStatus);
  apiServer.on("/api/logs", HTTP_GET, handleApiLogs);
  apiServer.on("/api/ping", HTTP_GET, handleApiPing);
  apiServer.on("/api/errors/clear", HTTP_POST, handleApiClearError);
  apiServer.begin();

  // WebSockets server
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);

  // Pin FreeRTOS tasks to cores cleanly:
  // Core 0: Network background task (DNS, API server, non-blocking sensor poll, email dispatch)
  xTaskCreatePinnedToCore(
    networkLoop,
    "networkTask",
    12288,
    NULL,
    1,
    &networkTask,
    0);

  // Core 1: Control task (WebServer, WebSockets, Schedules, Switches, Feeding Mode)
  xTaskCreatePinnedToCore(
    mainLoop,
    "mainTask",
    12288,
    NULL,
    1,
    &controlTask,
    1);
}

// Unused Arduino loop
void loop() {
  esp_task_wdt_delete(NULL);
  vTaskDelete(NULL);
}

// --- Core 0: Network & Sensor Worker Loop ---
void networkLoop(void* parameter) {
  esp_task_wdt_add(NULL);
  unsigned long lastEmailAttempt = 0;
  const unsigned long EMAIL_RETRY_INTERVAL = 30000;
  unsigned long lastOledScheduleCheck = 0;
  unsigned long lastFsFlush = 0;

  for (;;) {
    resetWatchdog();

    if (bootCrashCount > 0 && millis() > 60000) {
      bootCrashCount = 0;
    }

    if (sysState.isApActive) {
      dnsServer.processNextRequest();
    }

    apiServer.handleClient();
    pollSensorsNonBlocking();

    // OLED display schedule check (every 10s)
    if (millis() - lastOledScheduleCheck >= 10000) {
      applyOledSchedule();
      lastOledScheduleCheck = millis();
    }

    // Flush dirty logs to LittleFS periodically (every 15s)
    if (millis() - lastFsFlush >= 15000) {
      flushLogsToFs();
      lastFsFlush = millis();
    }

    // WiFi Reconnection Management
    if (WiFi.status() != WL_CONNECTED) {
      pendingApShutdown = false;
      if (!(sysState.activeErrors & ERR_WIFI) && !(sysState.acknowledgedErrors & ERR_WIFI)) {
        storeLogEntry("WiFi disconnected");
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.activeErrors |= ERR_WIFI;
          xSemaphoreGive(stateMutex);
        }
      }

      if (!sysState.isApActive) {
        WiFi.mode(WIFI_AP_STA);
        WiFi.setSleep(false);
        const char* curApSsid = strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid;
        const char* curApPw = strlen(wifiConfig.apPassword) > 0 ? wifiConfig.apPassword : fallbackApPassword;
        WiFi.softAP(curApSsid, curApPw);
        sysState.isApActive = true;
        dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());
        storeLogEntry("Fallback AP started");
      }

      if (millis() - lastWifiConnectAttempt >= WIFI_RECONNECT_INTERVAL) {
        if (!Update.isRunning() && strlen(wifiConfig.ssid) > 0) {
          WiFi.disconnect();
          WiFi.begin(wifiConfig.ssid, wifiConfig.password);
        }
        lastWifiConnectAttempt = millis();
      }
    } else {
      if ((sysState.activeErrors & ERR_WIFI) || (sysState.acknowledgedErrors & ERR_WIFI)) {
        storeLogEntry("WiFi reconnected");
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.activeErrors &= ~ERR_WIFI;
          sysState.acknowledgedErrors &= ~ERR_WIFI;
          xSemaphoreGive(stateMutex);
        }
      }

      if (sysState.isApActive) {
        if (!pendingApShutdown) {
          pendingApShutdown = true;
          apShutdownTime = millis() + 15000;
        } else if (millis() > apShutdownTime) {
          WiFi.softAPdisconnect(true);
          WiFi.mode(WIFI_STA);
          WiFi.setSleep(false);
          sysState.isApActive = false;
          pendingApShutdown = false;
          dnsServer.stop();
          storeLogEntry("Fallback AP stopped");
        }
      }
    }

    // NTP Retry
    if (!sysState.validTimeSync) {
      if (millis() - lastNtpRetry >= NTP_RETRY_INTERVAL) {
        lastNtpRetry = millis();
        attemptTimeSync();
        resetWatchdog();
      }
    }

    // Email Dispatch (Non-blocking intervals)
    unsigned long currentTime = millis();
    if (!startupemail && (currentTime - lastEmailAttempt > EMAIL_RETRY_INTERVAL)) {
      lastEmailAttempt = currentTime;
      sendEmailWithLogs("Device is powered on");
      startupemail = true;
      struct tm timeinfo;
      if (getRTCTime(&timeinfo)) {
        last90MinCheck = timeinfo.tm_hour * 3600 + timeinfo.tm_min * 60 + timeinfo.tm_sec;
      }
    }

    if (pointemail && (currentTime - lastEmailAttempt > EMAIL_RETRY_INTERVAL)) {
      lastEmailAttempt = currentTime;
      sendEmailWithLogs("Status Check");
      pointemail = false;
    }

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

// --- Core 1: Control & UI Loop ---
void mainLoop(void* parameter) {
  esp_task_wdt_add(NULL);
  unsigned long lastLEDUpdate = 0;
  unsigned long lastSecondCheck = 0;
  unsigned long lastOledBlinkTime = 0;

  for (;;) {
    server.handleClient();
    webSocket.loop();
    resetWatchdog();

    // Check physical hardware overrides
    checkoverride1();
    checkoverride2();

    // Process non-blocking light strobe
    if (lightStrobe.active && millis() >= lightStrobe.nextStepTime) {
      lightStrobe.step++;
      if (lightStrobe.step < TOGGLE_COUNT * 2) {
        digitalWrite(relay2, (lightStrobe.step % 2 == 0) ? HIGH : LOW);
        lightStrobe.nextStepTime = millis() + TOGGLE_DELAY;
      } else {
        digitalWrite(relay2, LOW);
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.relay2State = true;
          xSemaphoreGive(stateMutex);
        }
        lightStrobe.active = false;
        storeLogEntry("Lights activated.");
        requestWsBroadcast();
      }
    }

    // Update NeoPixel Status (every 500ms)
    if (millis() - lastLEDUpdate >= 500) {
      overrideLEDState();
      lastLEDUpdate = millis();
    }

    // Check OLED blink state for active sensor errors (every 500ms)
    if (millis() - lastOledBlinkTime >= 500) {
      if ((sysState.activeErrors & ERR_TEMP_INT) || (sysState.activeErrors & ERR_TEMP_EXT)) {
        sysState.oledBlinkState = !sysState.oledBlinkState;
        updateOLED(false);
      }
      lastOledBlinkTime = millis();
    }

    // Perform requested OLED update
    if (oledUpdatePending) {
      oledUpdatePending = false;
      updateOLED(false);
    }

    // Perform WebSocket broadcast safely on Core 1
    if (wsBroadcastPending) {
      wsBroadcastPending = false;
      broadcastRelayStates();
    }

    // Feeding Mode Countdown Check
    if (sysState.feedingModeActive && millis() >= sysState.feedingModeEndTime) {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.feedingModeActive = false;
        xSemaphoreGive(stateMutex);
      }
      storeLogEntry("Feeding Mode ended automatically");
      syncRelayHardware();
      requestWsBroadcast();
    }

    // 1-Second Interval Tasks (Schedules & Diagnostics)
    if (millis() - lastSecondCheck >= 1000) {
      lastSecondCheck = millis();

      if (sysState.validTimeSync) {
        checkSchedules();
        checkTemporarySchedules();

        struct tm timeinfo;
        if (getRTCTime(&timeinfo)) {
          unsigned long currentSeconds = timeinfo.tm_hour * 3600 + timeinfo.tm_min * 60 + timeinfo.tm_sec;

          // 90-minute periodic check
          if (currentSeconds - last90MinCheck >= CHECK_90MIN_INTERVAL) {
            if (hasLaunchedSchedules) {
              char timeStr[64];
              snprintf(timeStr, sizeof(timeStr), "Device is powered on at %02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
              storeLogEntry(timeStr);
            }
            last90MinCheck = currentSeconds;
            if (startupemail && !pointemail) {
              pointemail = true;
            }
          }

          // Midnight Day Change Routine
          static int prevDay = -1;
          if (prevDay == -1) {
            prevDay = timeinfo.tm_mday;
          } else if (timeinfo.tm_mday != prevDay) {
            char dBuf[48];
            snprintf(dBuf, sizeof(dBuf), "Day changed to: %d", timeinfo.tm_mday);
            storeLogEntry(dBuf);
            prevDay = timeinfo.tm_mday;
            last90MinCheck = 0;

            if (WiFi.status() == WL_CONNECTED) {
              attemptTimeSync();
            }

            if (sysState.pendingScheduledUpdate) {
              storeLogEntry("Executing scheduled firmware switch...");
              flushLogsToFs();
              delay(1000);
              bootCrashCount = 0;
              ESP.restart();
            }
          }

          // Auto-Reboot Check
          if (autoRebootConfig.enabled && millis() > 60000) {
            if (autoRebootConfig.days[timeinfo.tm_wday] && timeinfo.tm_hour == autoRebootConfig.hour && timeinfo.tm_min == autoRebootConfig.minute) {
              if (lastRebootCheckDay != timeinfo.tm_mday) {
                storeLogEntry("Scheduled Auto-Reboot triggering...");
                flushLogsToFs();
                delay(1000);
                bootCrashCount = 0;
                ESP.restart();
              }
            } else {
              lastRebootCheckDay = -1;
            }
          }
        }
      }
    }

    // Startup Schedule Reconciliation
    if (!hasLaunchedSchedules && sysState.validTimeSync) {
      checkScheduleslaunch();
      storeLogEntry("Startup Schedule Check Success");
      hasLaunchedSchedules = true;
      startupemail = false;
    }

    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
