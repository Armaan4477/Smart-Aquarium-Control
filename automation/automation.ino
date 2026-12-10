#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <WebSocketsServer.h>
#include <WiFiUdp.h>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <esp_task_wdt.h>
#include <esp_sntp.h>
#include <TimeLib.h>
#include <RTClib.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#define ENABLE_SMTP
#include <ReadyMail.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <time.h>
#include <Wire.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <Adafruit_NeoPixel.h>
#include <Update.h>
#include <rom/rtc.h>

#define FIRMWARE_VERSION "V20.9.1"
#define FIRMWARE_DATE "10/12/2026"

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
const int relay1 = 18;            // Wave Maker
const int relay2 = 19;            // Main Light
const int relay3 = 23;            // Air Pump
const int relay4 = 25;            // Secondary Light Control
const int switch1Pin = 33;        // Physical Switch 1
const int switch2Pin = 32;        // Physical Switch 2
const int errorLEDPin = 4;        // Status / Error NeoPixel
#define ONE_WIRE_BUS 26           // DS18B20 Water Temperature
#define EXTERNAL_ONE_WIRE_BUS 27  // DS18B20 Ambient Temperature
#define OLED_SDA 21               // I2C SDA (OLED & DS1307)
#define OLED_SCL 22               // I2C SCL (OLED & DS1307)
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
SemaphoreHandle_t stateMutex = NULL;     // Guards all sysState variables
SemaphoreHandle_t i2cMutex = NULL;       // Guards Wire (OLED + DS1307 RTC)
SemaphoreHandle_t sensorMutex = NULL;    // Guards 1-Wire sensor reads
SemaphoreHandle_t logMutex = NULL;       // Guards static log ring buffer
SemaphoreHandle_t littleFsMutex = NULL;  // Guards LittleFS file operations
SemaphoreHandle_t configMutex = NULL;    // Guards schedules, temporarySchedules, allowedIPs

TaskHandle_t sensorTaskHandle = NULL;
TaskHandle_t controlTaskHandle = NULL;

// --- Forward Declarations ---
void updateOLED(bool forceRedraw = false);
void setNeoPixelColor(uint8_t r, uint8_t g, uint8_t b);
void overrideLEDState();
void broadcastRelayStates();
void requestWsBroadcast();
void requestOledUpdate();
void storeLogEntry(const char* msg);
void storeLogEntry(const String& msg);
bool getRTCTime(struct tm* tm_info);
void attemptTimeSyncNonBlocking();
void syncFromRTC();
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
void recoverI2CBus();
void flushLogsToFs();

// --- Hardware & Driver Objects ---
Adafruit_SH1106G display = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
RTC_DS1307 rtc;
Adafruit_NeoPixel errorLED(1, errorLEDPin, NEO_GRB + NEO_KHZ800);
OneWire oneWire(ONE_WIRE_BUS);
OneWire externalOneWire(EXTERNAL_ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
DallasTemperature externalSensors(&externalOneWire);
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
  bool internalEnabled;
  bool externalEnabled;
  uint8_t magic;  // 0xC1 marks initialized enable flags; preserves 12-byte EEPROM layout
  uint8_t reserved;
};

struct DisplaySchedule {
  uint8_t magic;
  uint8_t brightness;       // 10..100 (step 10), stored in former alignment padding
  uint8_t brightnessMagic;  // 0xB1 marks initialized brightness; preserves 24-byte layout
  int onHour;
  int onMinute;
  int offHour;
  int offMinute;
  uint8_t overrideMode;  // 0=schedule, 1=always on, 2=always off
  bool enabled;
  uint8_t sensorDisplayMode;  // 0=dynamic, 1=force water, 2=force ambient, 3=force both
  uint8_t sensorModeMagic;    // 0xD2 marks initialized sensorDisplayMode; preserves 24-byte EEPROM layout
};
static_assert(sizeof(DisplaySchedule) == 24, "DisplaySchedule EEPROM layout size changed");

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

// --- Global Config & Static Collections (Zero-Heap) ---
WifiConfig wifiConfig;
NtpConfig ntpConfig;
AutoRebootConfig autoRebootConfig;
CalibrationData sensorCalibration = { 0.0f, 0.0f, true, true, 0xC1, 0 };
DisplaySchedule displaySchedule = { 0xDA, 100, 0xB1, 8, 0, 22, 0, 0, true, 0, 0xD2 };
EmailConfig emailConfig = { 0xE2, false, "", "", "" };
DockerConfig dockerConfig = { 0xD1, false };
ThemeConfig themeConfig = { 0xDC, false };
AuthConfig authConfig = { 0xA1, "Admin", "Admin" };

static Schedule schedules[MAX_SCHEDULES];
static size_t scheduleCount = 0;

static const int MAX_TEMP_SCHEDULES = 6;
static TemporarySchedule temporarySchedules[MAX_TEMP_SCHEDULES];
static size_t tempScheduleCount = 0;
static int tempScheduleIdCounter = 0;

static AllowedIP allowedIPs[MAX_ALLOWED_IPS];
static size_t allowedIPCount = 0;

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
  float internalRaw = 0.0f;
  float externalRaw = 0.0f;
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
  bool otaInProgress = false;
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
static volatile bool emailRequestPending = false;
static char pendingEmailTrigger[48] = "";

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

// Sensor reading state (Non-blocking 2-phase DS18B20 polling)
enum Ds18b20State { DS_IDLE,
                    DS_WAITING };
struct Ds18b20Poller {
  Ds18b20State state;
  unsigned long requestTime;
  unsigned long lastPoll;
  int consecutiveFailures;
  bool forcePoll;
};
static Ds18b20Poller waterPoller = { DS_IDLE, 0, 0, 0, false };
static Ds18b20Poller ambientPoller = { DS_IDLE, 0, 0, 0, false };
const int MAX_TEMP_FAILURES = 5;
const int MAX_EXTERNAL_TEMP_FAILURES = 3;

// Reconnection intervals
static unsigned long lastWifiConnectAttempt = 0;
const unsigned long WIFI_RECONNECT_INTERVAL = 30000;
static unsigned long lastNtpRetry = 0;
const unsigned long NTP_RETRY_INTERVAL = 30000;
static unsigned long lastRtcSyncCheck = 0;
const unsigned long RTC_SYNC_INTERVAL = 3600000;  // Hourly RTC drift check
static unsigned long apShutdownTime = 0;
static bool pendingApShutdown = false;

// Task forward declarations
void sensorAndBackgroundLoop(void* parameter);
void mainControlLoop(void* parameter);

// --- Watchdog Helper ---
inline void resetWatchdog() {
  esp_task_wdt_reset();
}

// --- Thread-Safe Event Flags ---
void requestWsBroadcast() {
  wsBroadcastPending = true;
}

void requestOledUpdate() {
  oledUpdatePending = true;
}

// --- I2C Bus Recovery ---
void recoverI2CBus() {
  Wire.end();
  pinMode(OLED_SDA, INPUT_PULLUP);
  pinMode(OLED_SCL, OUTPUT);
  for (int i = 0; i < 9; i++) {
    digitalWrite(OLED_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(OLED_SCL, HIGH);
    delayMicroseconds(5);
  }
  pinMode(OLED_SDA, INPUT);
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setTimeOut(50);
  Wire.setClock(400000);  // 400 kHz Fast Mode
}

// --- NeoPixel Control ---
void setNeoPixelColor(uint8_t r, uint8_t g, uint8_t b) {
  errorLED.setPixelColor(0, errorLED.Color(r, g, b));
  errorLED.show();
}

void overrideLEDState() {
  uint16_t errors = 0;
  bool ov1 = false, ov2 = false;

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
  time_t now = time(NULL);
  if (now < 1700000000) return false;  // Sanity check year > 2023
  return (localtime_r(&now, tm_info) != NULL);
}

// --- In-Memory Log Ring Buffer Implementation (Zero-Heap) ---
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
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    if (!sysState.spiffsInitialized) {
      xSemaphoreGive(stateMutex);
      return;
    }
    xSemaphoreGive(stateMutex);
  }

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

// Flush logs to LittleFS cleanly with minimal flash lock
void flushLogsToFs() {
  bool canFlush = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    canFlush = sysState.spiffsInitialized && !sysState.otaInProgress;
    xSemaphoreGive(stateMutex);
  }
  if (!canFlush || !logsDirty) return;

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
    snprintf(chunk, sizeof(chunk), "%s{\"id\":%u,\"timestamp\":\"%s\",\"message\":\"",
             (i > 0) ? "," : "", e.id, e.timestamp);
    srv.sendContent(chunk);

    char escBuf[MAX_LOG_MSG_LEN * 2 + 8];
    size_t outIdx = 0;
    for (const char* p = e.message; *p && outIdx < sizeof(escBuf) - 4; p++) {
      if (*p == '"') {
        escBuf[outIdx++] = '\\';
        escBuf[outIdx++] = '"';
      } else if (*p == '\\') {
        escBuf[outIdx++] = '\\';
        escBuf[outIdx++] = '\\';
      } else if (*p == '\n') {
        escBuf[outIdx++] = '\\';
        escBuf[outIdx++] = 'n';
      } else if (*p == '\r') {
        continue;
      } else {
        escBuf[outIdx++] = *p;
      }
    }
    escBuf[outIdx++] = '"';
    escBuf[outIdx++] = '}';
    escBuf[outIdx] = '\0';
    srv.sendContent(escBuf);
  }

  srv.sendContent("]}");
  srv.sendContent("");  // Cleanly terminates chunked transfer
  xSemaphoreGive(logMutex);
}

// --- Relay Hardware Synchronization (Physical Switch Priority Guaranteed) ---
void syncRelayHardware() {
  bool ov1 = false, ov2 = false, feed = false;
  bool r1 = false, r2 = false, r3 = false, r4 = false;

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
    digitalWrite(relay1, LOW);  // Active LOW = ON
    digitalWrite(relay3, LOW);  // Active LOW = ON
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
  bool ov1 = false, ov2 = false;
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
  bool ov1 = false, ov2 = false;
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

  char msg[416];
  snprintf(msg, sizeof(msg),
           "{\"relay1\":%s,\"relay2\":%s,\"relay3\":%s,"
           "\"temperature\":%.1f,\"externalTemperature\":%.1f,"
           "\"internalRawTemp\":%.2f,\"externalRawTemp\":%.2f,"
           "\"internalEnabled\":%s,\"externalEnabled\":%s,"
           "\"override1\":%s,\"override2\":%s,"
           "\"feedingModeActive\":%s,\"feedingModeTimeRemaining\":%ld,"
           "\"relay1Name\":\"WaveMaker\",\"relay2Name\":\"Light\",\"relay3Name\":\"Air Pump\"}",
           (s.relay1State || s.overrideRelay1) ? "true" : "false",
           (s.relay2State || s.overrideRelay2) ? "true" : "false",
           (s.relay3State || s.overrideRelay1) ? "true" : "false",
           s.waterTemp, s.externalTemp,
           internalRaw, externalRaw,
           sensorCalibration.internalEnabled ? "true" : "false",
           sensorCalibration.externalEnabled ? "true" : "false",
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

    char msg[416];
    snprintf(msg, sizeof(msg),
             "{\"relay1\":%s,\"relay2\":%s,\"relay3\":%s,"
             "\"temperature\":%.1f,\"externalTemperature\":%.1f,"
             "\"internalRawTemp\":%.2f,\"externalRawTemp\":%.2f,"
             "\"internalEnabled\":%s,\"externalEnabled\":%s,"
             "\"override1\":%s,\"override2\":%s,"
             "\"feedingModeActive\":%s,\"feedingModeTimeRemaining\":%ld,"
             "\"relay1Name\":\"WaveMaker\",\"relay2Name\":\"Light\",\"relay3Name\":\"Air Pump\"}",
             (s.relay1State || s.overrideRelay1) ? "true" : "false",
             (s.relay2State || s.overrideRelay2) ? "true" : "false",
             (s.relay3State || s.overrideRelay1) ? "true" : "false",
             s.waterTemp, s.externalTemp,
             internalRaw, externalRaw,
             sensorCalibration.internalEnabled ? "true" : "false",
             sensorCalibration.externalEnabled ? "true" : "false",
             s.overrideRelay1 ? "true" : "false",
             s.overrideRelay2 ? "true" : "false",
             s.feedingModeActive ? "true" : "false",
             timeRemaining);

    webSocket.sendTXT(num, msg);
  }
}

// --- OLED Display Rendering (Core 1 Only, Thread-Safe with Dirty Tracking) ---
void drawOledHalfSensor(int xOffset, const char* label, int labelX,
                        bool enabled, float temp, bool activeErr, bool ackErr, bool blinkState) {
  display.setTextSize(1);
  display.setCursor(labelX, 0);
  display.print(label);

  if (!enabled) {
    display.setTextSize(2);
    display.setCursor(xOffset + 13, 31);
    display.print("OFF");
  } else if (activeErr) {
    if (blinkState) {
      display.setTextSize(4);
      display.setCursor(xOffset + 19, 20);
      display.print("E");
    }
  } else if (ackErr) {
    display.setTextSize(4);
    display.setCursor(xOffset + 7, 20);
    display.print("--");
  } else {
    char buf[8];
    dtostrf(temp, 4, 1, buf);
    display.setTextSize(2);
    int numW = strlen(buf) * 12;
    int x = xOffset + max(0, (62 - numW) / 2);
    display.setCursor(x, 31);
    display.print(buf);
    display.drawCircle(x + numW + 3, 31 + 4, 3, SH110X_WHITE);
  }
}

void drawOledSingleSensor(const char* label, bool enabled, float temp, bool activeErr, bool ackErr, bool blinkState) {
  display.setTextSize(2);
  int labelW = strlen(label) * 12;
  display.setCursor(max(0, (SCREEN_WIDTH - labelW) / 2), 0);
  display.print(label);
  display.drawFastHLine(0, 18, SCREEN_WIDTH, SH110X_WHITE);

  if (!enabled) {
    display.setTextSize(4);
    display.setCursor(28, 26);
    display.print("OFF");
  } else if (activeErr) {
    if (blinkState) {
      display.setTextSize(4);
      display.setCursor(28, 26);
      display.print("ERR");
    }
  } else if (ackErr) {
    display.setTextSize(4);
    display.setCursor(40, 26);
    display.print("--");
  } else {
    char buf[8];
    dtostrf(temp, 4, 1, buf);
    int textSize = (strlen(buf) <= 4) ? 4 : 3;
    int charW = 6 * textSize;
    int charH = 8 * textSize;
    int numW = strlen(buf) * charW;
    int circleR = (textSize == 4) ? 4 : 3;
    int totalW = numW + 4 + (circleR * 2);
    int x = max(0, (SCREEN_WIDTH - totalW) / 2);
    int y = 19 + ((SCREEN_HEIGHT - 19 - charH) / 2);
    display.setTextSize(textSize);
    display.setCursor(x, y);
    display.print(buf);
    display.drawCircle(x + numW + 4 + circleR, y + circleR + 2, circleR, SH110X_WHITE);
  }
}

inline uint8_t oledContrastForPercent(uint8_t pct) {
  int clamped = constrain((int)pct, 10, 100);
  return (uint8_t)((clamped * 255) / 100);
}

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
  static bool lastRenderedIntEn = true;
  static bool lastRenderedExtEn = true;
  static uint8_t lastRenderedSensorMode = 0xFF;
  static uint8_t lastRenderedBrightness = 0xFF;
  static uint16_t lastRenderedActiveErr = 0xFFFF;
  static uint16_t lastRenderedAckErr = 0xFFFF;
  static bool lastRenderedOledState = false;
  static bool lastRenderedBlink = false;

  bool intEn = sensorCalibration.internalEnabled;
  bool extEn = sensorCalibration.externalEnabled;
  uint8_t sensorMode = displaySchedule.sensorDisplayMode;
  uint8_t brightness = displaySchedule.brightness;

  bool stateChanged = forceRedraw || (s.oledPhysicalState != lastRenderedOledState) || (intEn != lastRenderedIntEn) || (extEn != lastRenderedExtEn) || (sensorMode != lastRenderedSensorMode) || (brightness != lastRenderedBrightness) || (fabs(s.waterTemp - lastRenderedWater) >= 0.05f) || (fabs(s.externalTemp - lastRenderedExt) >= 0.05f) || (s.activeErrors != lastRenderedActiveErr) || (s.acknowledgedErrors != lastRenderedAckErr) || (s.oledBlinkState != lastRenderedBlink);

  if (!stateChanged) return;

  if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;

  if (forceRedraw || brightness != lastRenderedBrightness) {
    display.setContrast(oledContrastForPercent(brightness));
    lastRenderedBrightness = brightness;
  }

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

  // Resolve effective layout: 1=Water single, 2=Ambient single, 3=50/50 split
  uint8_t effectiveLayout = 3;
  if (sensorMode == 1) {
    effectiveLayout = 1;
  } else if (sensorMode == 2) {
    effectiveLayout = 2;
  } else if (sensorMode == 0 && (intEn != extEn)) {
    effectiveLayout = intEn ? 1 : 2;
  }

  if (effectiveLayout == 1) {
    drawOledSingleSensor("WATER", intEn, s.waterTemp,
                         (s.activeErrors & ERR_TEMP_INT) != 0,
                         (s.acknowledgedErrors & ERR_TEMP_INT) != 0,
                         s.oledBlinkState);
  } else if (effectiveLayout == 2) {
    drawOledSingleSensor("AMBIENT", extEn, s.externalTemp,
                         (s.activeErrors & ERR_TEMP_EXT) != 0,
                         (s.acknowledgedErrors & ERR_TEMP_EXT) != 0,
                         s.oledBlinkState);
  } else {
    display.drawFastVLine(63, 0, SCREEN_HEIGHT, SH110X_WHITE);
    display.drawFastHLine(0, 10, 63, SH110X_WHITE);
    display.drawFastHLine(65, 10, 63, SH110X_WHITE);

    drawOledHalfSensor(0, "WATER", 12, intEn, s.waterTemp,
                       (s.activeErrors & ERR_TEMP_INT) != 0,
                       (s.acknowledgedErrors & ERR_TEMP_INT) != 0,
                       s.oledBlinkState);
    drawOledHalfSensor(65, "AMBIENT", 74, extEn, s.externalTemp,
                       (s.activeErrors & ERR_TEMP_EXT) != 0,
                       (s.acknowledgedErrors & ERR_TEMP_EXT) != 0,
                       s.oledBlinkState);
  }

  display.display();
  xSemaphoreGive(i2cMutex);

  lastRenderedWater = s.waterTemp;
  lastRenderedExt = s.externalTemp;
  lastRenderedIntEn = intEn;
  lastRenderedExtEn = extEn;
  lastRenderedSensorMode = sensorMode;
  lastRenderedActiveErr = s.activeErrors;
  lastRenderedAckErr = s.acknowledgedErrors;
  lastRenderedOledState = s.oledPhysicalState;
  lastRenderedBlink = s.oledBlinkState;
}

void applyOledSchedule() {
  bool timeSync = false;
  bool curOledState = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    timeSync = sysState.validTimeSync;
    curOledState = sysState.oledPhysicalState;
    xSemaphoreGive(stateMutex);
  }

  if (!timeSync) {
    if (curOledState) {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.oledPhysicalState = false;
        xSemaphoreGive(stateMutex);
      }
      requestOledUpdate();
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

  if (newState != curOledState) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.oledPhysicalState = newState;
      xSemaphoreGive(stateMutex);
    }
    requestOledUpdate();
  }
}

// --- Non-Blocking Time Synchronization ---
void attemptTimeSyncNonBlocking() {
  if (WiFi.status() != WL_CONNECTED) return;

  // Initialize or reconfigure SNTP in background
  configTime(gmtOffset_sec, daylightOffset_sec, ntpConfig.server);

  struct tm timeinfo;
  // Non-blocking check (50ms timeout)
  bool synced = getLocalTime(&timeinfo, 50);

  if (synced && timeinfo.tm_year >= 123) {  // Year >= 2023
    bool wasSynced = false;
    bool rtcAvail = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      wasSynced = sysState.validTimeSync;
      sysState.validTimeSync = true;
      sysState.validDateSync = true;
      sysState.activeErrors &= ~ERR_NTP;
      sysState.acknowledgedErrors &= ~ERR_NTP;
      rtcAvail = sysState.rtcAvailable;
      xSemaphoreGive(stateMutex);
    }

    if (!wasSynced) {
      storeLogEntry("Time and Date sync successful");
    }

    // Mirror to DS1307 under I2C lock
    if (rtcAvail) {
      if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        rtc.adjust(DateTime(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                            timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec));
        xSemaphoreGive(i2cMutex);
        storeLogEntry("DS1307 updated from NTP");
      }
    }
  } else {
    // Fall back to DS1307 RTC if NTP hasn't synced
    syncFromRTC();
  }
}

// Synchronize system clock from DS1307 Hardware RTC if available
void syncFromRTC() {
  bool rtcAvail = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    rtcAvail = sysState.rtcAvailable;
    xSemaphoreGive(stateMutex);
  }
  if (!rtcAvail) return;

  if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    if (rtc.isrunning()) {
      DateTime now = rtc.now();
      xSemaphoreGive(i2cMutex);
      if (now.year() >= 2024 && now.year() <= 2099) {
        struct timeval tv;
        tv.tv_sec = (time_t)(now.unixtime() - gmtOffset_sec);
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
        configTime(gmtOffset_sec, daylightOffset_sec, "");

        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.validTimeSync = true;
          sysState.validDateSync = true;
          xSemaphoreGive(stateMutex);
        }
      }
    } else {
      xSemaphoreGive(i2cMutex);
    }
  }
}

// --- EEPROM Load & Save Implementations (Guarded by configMutex) ---
void saveSchedulesToEEPROM() {
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  int addr = SCHEDULE_START_ADDR;
  EEPROM.write(addr, (uint8_t)scheduleCount);
  addr++;
  for (size_t i = 0; i < scheduleCount; i++) {
    EEPROM.put(addr, schedules[i]);
    addr += SCHEDULE_SIZE;
  }
  EEPROM.commit();
  xSemaphoreGive(configMutex);
}

void loadSchedulesFromEEPROM() {
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  scheduleCount = 0;
  int addr = SCHEDULE_START_ADDR;
  int count = EEPROM.read(addr);
  if (count == 255 || count < 0 || count > MAX_SCHEDULES) {
    count = 0;
  }
  addr++;
  for (int i = 0; i < count && i < MAX_SCHEDULES; i++) {
    Schedule s;
    EEPROM.get(addr, s);
    if (s.relayNumber >= 1 && s.relayNumber <= 4 && s.onHour >= 0 && s.onHour <= 23 && s.offHour >= 0 && s.offHour <= 23) {
      schedules[scheduleCount++] = s;
    }
    addr += SCHEDULE_SIZE;
  }
  xSemaphoreGive(configMutex);
}

void saveIpAllowlistToEEPROM() {
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  int addr = IP_ALLOWLIST_ADDR;
  EEPROM.write(addr, (uint8_t)allowedIPCount);
  addr++;
  for (size_t i = 0; i < allowedIPCount; i++) {
    EEPROM.put(addr, allowedIPs[i]);
    addr += sizeof(AllowedIP);
  }
  EEPROM.commit();
  xSemaphoreGive(configMutex);
}

void loadIpAllowlistFromEEPROM() {
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  allowedIPCount = 0;
  int addr = IP_ALLOWLIST_ADDR;
  int count = EEPROM.read(addr);
  if (count == 255 || count < 0 || count > MAX_ALLOWED_IPS) {
    count = 0;
  }
  addr++;
  for (int i = 0; i < count && i < MAX_ALLOWED_IPS; i++) {
    AllowedIP ip;
    EEPROM.get(addr, ip);
    ip.ip[15] = '\0';
    ip.note[15] = '\0';
    allowedIPs[allowedIPCount++] = ip;
    addr += sizeof(AllowedIP);
  }
  xSemaphoreGive(configMutex);
}

void saveCalibrationSettings() {
  sensorCalibration.magic = 0xC1;
  sensorCalibration.reserved = 0;
  EEPROM.put(CALIBRATION_START_ADDR, sensorCalibration);
  EEPROM.commit();
  storeLogEntry("Sensor control settings saved to EEPROM");
}

void loadCalibrationSettings() {
  CalibrationData storedData;
  EEPROM.get(CALIBRATION_START_ADDR, storedData);
  if (storedData.internalOffset >= -10.0f && storedData.internalOffset <= 10.0f && storedData.externalOffset >= -10.0f && storedData.externalOffset <= 10.0f) {
    if (storedData.magic == 0xC1) {
      sensorCalibration = storedData;
    } else {
      sensorCalibration.internalOffset = storedData.internalOffset;
      sensorCalibration.externalOffset = storedData.externalOffset;
      sensorCalibration.internalEnabled = true;
      sensorCalibration.externalEnabled = true;
      storeLogEntry("Migrated sensor control settings in EEPROM");
      saveCalibrationSettings();
    }
  } else {
    sensorCalibration = { 0.0f, 0.0f, true, true, 0xC1, 0 };
    storeLogEntry("Using default sensor control settings");
    saveCalibrationSettings();
  }
}

void saveDisplaySchedule() {
  displaySchedule.magic = 0xDA;
  displaySchedule.brightnessMagic = 0xB1;
  displaySchedule.sensorModeMagic = 0xD2;
  EEPROM.put(DISPLAY_SCHEDULE_ADDR, displaySchedule);
  EEPROM.commit();
  storeLogEntry("Display schedule saved to EEPROM");
}

void loadDisplaySchedule() {
  DisplaySchedule stored;
  EEPROM.get(DISPLAY_SCHEDULE_ADDR, stored);
  if (stored.magic == 0xDA && stored.onHour >= 0 && stored.onHour <= 23 && stored.onMinute >= 0 && stored.onMinute <= 59 && stored.offHour >= 0 && stored.offHour <= 23 && stored.offMinute >= 0 && stored.offMinute <= 59 && stored.overrideMode <= 2) {
    bool needsMigration = false;
    displaySchedule = stored;
    if (stored.sensorModeMagic != 0xD2 || stored.sensorDisplayMode > 3) {
      displaySchedule.sensorDisplayMode = 0;
      needsMigration = true;
    }
    if (stored.brightnessMagic != 0xB1 || stored.brightness < 10 || stored.brightness > 100) {
      displaySchedule.brightness = 100;
      needsMigration = true;
    }
    if (needsMigration) {
      storeLogEntry("Migrated display control settings in EEPROM");
      saveDisplaySchedule();
    }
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

// --- Emergency Physical Switch Debounce Engine (With True State Restoration) ---
void checkoverride1() {
  bool currentReading = (digitalRead(switch1Pin) == LOW);
  if (currentReading != switch1LastState) {
    if (currentReading) {
      switch1PressStartTime = millis();
    }
    switch1LastState = currentReading;
  }

  bool ov1 = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (currentReading && !ov1 && (millis() - switch1PressStartTime >= HOLD_DURATION)) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.overrideRelay1 = true;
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
    // Restore scheduled state rather than leaving relays stuck ON
    checkScheduleslaunch();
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

  bool ov2 = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    ov2 = sysState.overrideRelay2;
    xSemaphoreGive(stateMutex);
  } else {
    return;
  }

  if (currentReading && !ov2 && (millis() - switch2PressStartTime >= HOLD_DURATION)) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      sysState.overrideRelay2 = true;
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
    // Restore scheduled state rather than leaving relays stuck ON
    checkScheduleslaunch();
    syncRelayHardware();
    storeLogEntry("Lights override deactivated");
    requestWsBroadcast();
  }
}

// --- Schedule Checking Engines (Resilient to Loop Jitter) ---
static int lastCheckedScheduleHour = -1;
static int lastCheckedScheduleMinute = -1;
static int lastCheckedScheduleDay = -1;

void checkSchedules() {
  struct tm timeinfo;
  if (!getRTCTime(&timeinfo)) return;

  int hours = timeinfo.tm_hour;
  int minutes = timeinfo.tm_min;
  int weekdayIndex = timeinfo.tm_wday;

  // Fire once per minute transition
  if (hours == lastCheckedScheduleHour && minutes == lastCheckedScheduleMinute && weekdayIndex == lastCheckedScheduleDay) {
    return;
  }
  lastCheckedScheduleHour = hours;
  lastCheckedScheduleMinute = minutes;
  lastCheckedScheduleDay = weekdayIndex;

  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;

  for (size_t i = 0; i < scheduleCount; i++) {
    const Schedule& schedule = schedules[i];
    if (!schedule.enabled || !schedule.daysOfWeek[weekdayIndex]) continue;

    if (hours == schedule.onHour && minutes == schedule.onMinute) {
      activateRelay(schedule.relayNumber, false);
    } else if (hours == schedule.offHour && minutes == schedule.offMinute) {
      deactivateRelay(schedule.relayNumber, false);
    }
  }

  xSemaphoreGive(configMutex);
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

  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    for (size_t i = 0; i < scheduleCount; i++) {
      const Schedule& schedule = schedules[i];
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
    xSemaphoreGive(configMutex);
  } else {
    return;
  }

  bool ov1 = false, ov2 = false;
  bool r1 = false, r2 = false, r3 = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    ov1 = sysState.overrideRelay1;
    ov2 = sysState.overrideRelay2;
    r1 = sysState.relay1State;
    r2 = sysState.relay2State;
    r3 = sysState.relay3State;
    xSemaphoreGive(stateMutex);
  }

  if (!ov1) {
    if (relay1ShouldBeOn && !r1) activateRelay(1, false);
    else if (!relay1ShouldBeOn && r1) deactivateRelay(1, false);

    if (relay3ShouldBeOn && !r3) activateRelay(3, false);
    else if (!relay3ShouldBeOn && r3) deactivateRelay(3, false);
  }

  if (!ov2) {
    if (relay2ShouldBeOn && !r2) activateRelay(2, false);
    else if (!relay2ShouldBeOn && r2) deactivateRelay(2, false);
  }
}

void checkTemporarySchedules() {
  struct tm timeinfo;
  if (!getRTCTime(&timeinfo)) return;

  int hours = timeinfo.tm_hour;
  int minutes = timeinfo.tm_min;

  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;

  for (size_t i = 0; i < tempScheduleCount;) {
    TemporarySchedule& schedule = temporarySchedules[i];
    bool shouldRemove = false;

    if (!schedule.enabled) {
      i++;
      continue;
    }

    if (schedule.hasOnTime && !schedule.onFired && hours == schedule.onHour && minutes == schedule.onMinute) {
      activateRelay(schedule.relayNumber, false);
      schedule.onFired = true;
    }

    if (schedule.hasOffTime && !schedule.offFired && hours == schedule.offHour && minutes == schedule.offMinute) {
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
      for (size_t j = i; j + 1 < tempScheduleCount; j++) {
        temporarySchedules[j] = temporarySchedules[j + 1];
      }
      tempScheduleCount--;
    } else {
      i++;
    }
  }

  xSemaphoreGive(configMutex);
}

// --- Non-Blocking Sensor Polling Implementations ---
// Reject 85.0°C power-on scratchpad reading as well as disconnect/out-of-range values
inline bool isValidDs18b20Temp(float tempC) {
  return tempC != DEVICE_DISCONNECTED_C && tempC > -50.0f && tempC < 110.0f && tempC != 85.0f;
}

// Shared 2-phase non-blocking DS18B20 poller: Request -> Wait 750ms -> Read
void pollDs18b20Channel(DallasTemperature& bus, Ds18b20Poller& poller,
                        bool enabled, unsigned long pollIntervalMs, int maxFailures,
                        uint16_t errBit, float offset,
                        float* outCalibrated, float* outRaw,
                        const char* restoreLogMsg, const char* failLogFmt,
                        const char* emailTrigger) {
  if (!enabled) {
    poller.state = DS_IDLE;
    poller.consecutiveFailures = 0;
    poller.forcePoll = false;
    bool clearedError = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      if ((sysState.activeErrors & errBit) || (sysState.acknowledgedErrors & errBit)) {
        sysState.activeErrors &= ~errBit;
        sysState.acknowledgedErrors &= ~errBit;
        clearedError = true;
      }
      xSemaphoreGive(stateMutex);
    }
    if (clearedError) {
      requestWsBroadcast();
      requestOledUpdate();
    }
    return;
  }

  unsigned long now = millis();

  if (poller.state == DS_IDLE) {
    if (poller.forcePoll || (now - poller.lastPoll >= pollIntervalMs)) {
      if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        bus.requestTemperatures();
        poller.requestTime = millis();
        poller.state = DS_WAITING;
        poller.forcePoll = false;
        xSemaphoreGive(sensorMutex);
      }
    }
    return;
  }

  if (now - poller.requestTime < 750) return;

  float tempC = DEVICE_DISCONNECTED_C;
  if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    tempC = bus.getTempCByIndex(0);
    xSemaphoreGive(sensorMutex);
  }
  poller.state = DS_IDLE;
  poller.lastPoll = millis();

  if (isValidDs18b20Temp(tempC)) {
    float calTemp = tempC + offset;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      *outCalibrated = calTemp;
      *outRaw = tempC;
      if (restoreLogMsg && (sysState.activeErrors & errBit)) {
        storeLogEntry(restoreLogMsg);
      }
      sysState.activeErrors &= ~errBit;
      sysState.acknowledgedErrors &= ~errBit;
      xSemaphoreGive(stateMutex);
    }
    poller.consecutiveFailures = 0;
    requestWsBroadcast();
    requestOledUpdate();
  } else {
    poller.consecutiveFailures++;
    if (poller.consecutiveFailures >= maxFailures) {
      bool shouldEmail = false;
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (!(sysState.activeErrors & errBit) && !(sysState.acknowledgedErrors & errBit)) {
          sysState.activeErrors |= errBit;
          shouldEmail = true;
        } else if (!(sysState.acknowledgedErrors & errBit)) {
          sysState.activeErrors |= errBit;
        }
        xSemaphoreGive(stateMutex);
      }
      if (shouldEmail) {
        char failBuf[64];
        snprintf(failBuf, sizeof(failBuf), failLogFmt, poller.consecutiveFailures);
        storeLogEntry(failBuf);
        if (!emailInProgress && !emailRequestPending) {
          strlcpy(pendingEmailTrigger, emailTrigger, sizeof(pendingEmailTrigger));
          emailRequestPending = true;
        }
      }
      requestOledUpdate();
    }
  }
}

void pollSensorsNonBlocking() {
  bool otaActive = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    otaActive = sysState.otaInProgress;
    xSemaphoreGive(stateMutex);
  }
  if (otaActive) return;

  // 1) DS18B20 Water Temperature (Every 20s)
  pollDs18b20Channel(sensors, waterPoller, sensorCalibration.internalEnabled,
                     20000, MAX_TEMP_FAILURES,
                     ERR_TEMP_INT, sensorCalibration.internalOffset,
                     &sysState.waterTemp, &sysState.internalRaw,
                     "Water temperature sensor restored",
                     "Error: Water Temp sensor failed %d times",
                     "Water Temperature Sensor Error");

  // 2) DS18B20 Ambient Temperature (Every 60s)
  pollDs18b20Channel(externalSensors, ambientPoller, sensorCalibration.externalEnabled,
                     60000, MAX_EXTERNAL_TEMP_FAILURES,
                     ERR_TEMP_EXT, sensorCalibration.externalOffset,
                     &sysState.externalTemp, &sysState.externalRaw,
                     "Ambient temperature sensor restored",
                     "Error: Ambient Temp sensor failed %d times",
                     "Ambient Temperature Sensor Error");
}

// Immediate raw temperature reading for calibration / status
void tempTemperature() {
  if (xSemaphoreTake(sensorMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
    float tempC = sensorCalibration.internalEnabled ? sensors.getTempCByIndex(0) : DEVICE_DISCONNECTED_C;
    float externalTempC = sensorCalibration.externalEnabled ? externalSensors.getTempCByIndex(0) : DEVICE_DISCONNECTED_C;
    xSemaphoreGive(sensorMutex);

    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (sensorCalibration.internalEnabled && isValidDs18b20Temp(tempC)) {
        sysState.waterTemp = tempC + sensorCalibration.internalOffset;
        sysState.internalRaw = tempC;
      }
      if (sensorCalibration.externalEnabled && isValidDs18b20Temp(externalTempC)) {
        sysState.externalTemp = externalTempC + sensorCalibration.externalOffset;
        sysState.externalRaw = externalTempC;
      }
      xSemaphoreGive(stateMutex);
    }
  }
}

// --- Heap-Safe Email Dispatch (Checks Contiguous Heap & Limits TLS Buffers) ---
void sendEmailWithLogs(const char* trigger) {
  if (!emailConfig.enabled || WiFi.status() != WL_CONNECTED || emailInProgress) return;

  // Protect against mbedTLS OOM crash: require contiguous allocatable heap block >= 30KB
  size_t maxAlloc = ESP.getMaxAllocHeap();
  if (maxAlloc < 30000) {
    char warn[64];
    snprintf(warn, sizeof(warn), "Email skipped: Low max heap block (%u B)", (unsigned int)maxAlloc);
    storeLogEntry(warn);
    return;
  }

  emailInProgress = true;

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

  // Generate logs attachment directly using fixed buffer
  static char logAttachmentBuf[3072];
  size_t offset = snprintf(logAttachmentBuf, sizeof(logAttachmentBuf), "{\"logs\":[");
  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
    size_t start = (logCount == MAX_LOG_ENTRIES) ? logHead : 0;
    for (size_t i = 0; i < logCount && offset < sizeof(logAttachmentBuf) - 128; i++) {
      size_t idx = (start + i) % MAX_LOG_ENTRIES;
      const StaticLogEntry& e = logRingBuffer[idx];
      offset += snprintf(logAttachmentBuf + offset, sizeof(logAttachmentBuf) - offset,
                         "%s{\"id\":%u,\"timestamp\":\"%s\",\"message\":\"",
                         (i > 0) ? "," : "", e.id, e.timestamp);
      for (const char* p = e.message; *p && offset < sizeof(logAttachmentBuf) - 32; p++) {
        if (*p == '"') {
          logAttachmentBuf[offset++] = '\\';
          logAttachmentBuf[offset++] = '"';
        } else if (*p == '\\') {
          logAttachmentBuf[offset++] = '\\';
          logAttachmentBuf[offset++] = '\\';
        } else if (*p == '\n') {
          logAttachmentBuf[offset++] = '\\';
          logAttachmentBuf[offset++] = 'n';
        } else if (*p == '\r') {
          continue;
        } else {
          logAttachmentBuf[offset++] = *p;
        }
      }
      offset += snprintf(logAttachmentBuf + offset, sizeof(logAttachmentBuf) - offset, "\"}");
    }
    xSemaphoreGive(logMutex);
  }
  snprintf(logAttachmentBuf + offset, sizeof(logAttachmentBuf) - offset, "]}");

  ssl_client.stop();
  ssl_client.setInsecure();
  ssl_client.setHandshakeTimeout(10);

  SMTPMessage message;
  message.headers.add(rfc822_from, "Aquarium Control <" + String(emailConfig.senderAccount) + ">");
  message.headers.add(rfc822_to, "User <" + String(emailConfig.recipient) + ">");
  message.headers.add(rfc822_subject, String(emailSubject) + " - " + trigger);

  char waterTempStr[16];
  char extTempStr[16];
  if (sensorCalibration.internalEnabled) {
    snprintf(waterTempStr, sizeof(waterTempStr), "%.1f °C", s.waterTemp);
  } else {
    strlcpy(waterTempStr, "Disabled", sizeof(waterTempStr));
  }
  if (sensorCalibration.externalEnabled) {
    snprintf(extTempStr, sizeof(extTempStr), "%.1f °C", s.externalTemp);
  } else {
    strlcpy(extTempStr, "Disabled", sizeof(extTempStr));
  }

  char bodyBuf[600];
  snprintf(bodyBuf, sizeof(bodyBuf),
           "Aquarium Control System Report\n"
           "Event: %s\n"
           "Timestamp: %s\n\n"
           "System Status:\n"
           "Water Temperature: %s\n"
           "Ambient Temperature: %s\n"
           "Relay 1 (WaveMaker): %s\n"
           "Relay 2 (Light): %s\n"
           "Relay 3 (Air Pump): %s\n"
           "Override 1: %s\n"
           "Override 2: %s\n"
           "Total Active Errors: %d\n"
           "Total Acknowledged Errors: %d\n\n"
           "Full logs are attached as logs.json",
           trigger, formattedTime,
           waterTempStr, extTempStr,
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
  attachment.attach_file.blob = reinterpret_cast<const uint8_t*>(logAttachmentBuf);
  attachment.attach_file.blob_size = strlen(logAttachmentBuf);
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

// --- Zero-Heap Authentication Helper ---
bool checkAuthentication() {
  IPAddress clientIP = server.client().remoteIP();
  // Check fallback AP subnet: 192.168.4.x
  if (clientIP[0] == 192 && clientIP[1] == 168 && clientIP[2] == 4) {
    return true;
  }

  char clientIPStr[16];
  snprintf(clientIPStr, sizeof(clientIPStr), "%u.%u.%u.%u", clientIP[0], clientIP[1], clientIP[2], clientIP[3]);

  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    for (size_t i = 0; i < allowedIPCount; i++) {
      if (strncmp(clientIPStr, allowedIPs[i].ip, 16) == 0) {
        xSemaphoreGive(configMutex);
        return true;
      }
    }
    xSemaphoreGive(configMutex);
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
  bool ov1 = false, state = false;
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
  bool ov2 = false, state = false;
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
  bool ov1 = false, state = false;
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

// Zero-heap streaming backup response
void handleBackup() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "");

  char chunk[256];
  snprintf(chunk, sizeof(chunk), "{\"version\":\"%s\",\"schedules\":[", FIRMWARE_VERSION);
  server.sendContent(chunk);

  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    for (size_t i = 0; i < scheduleCount; i++) {
      const Schedule& s = schedules[i];
      snprintf(chunk, sizeof(chunk),
               "%s{\"relayNumber\":%d,\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,\"enabled\":%s,\"daysOfWeek\":[%s,%s,%s,%s,%s,%s,%s]}",
               (i > 0) ? "," : "", s.relayNumber, s.onHour, s.onMinute, s.offHour, s.offMinute,
               s.enabled ? "true" : "false",
               s.daysOfWeek[0] ? "true" : "false", s.daysOfWeek[1] ? "true" : "false",
               s.daysOfWeek[2] ? "true" : "false", s.daysOfWeek[3] ? "true" : "false",
               s.daysOfWeek[4] ? "true" : "false", s.daysOfWeek[5] ? "true" : "false",
               s.daysOfWeek[6] ? "true" : "false");
      server.sendContent(chunk);
    }
    xSemaphoreGive(configMutex);
  }
  server.sendContent("],");

  snprintf(chunk, sizeof(chunk),
           "\"sensorCalibration\":{\"internalOffset\":%.2f,\"externalOffset\":%.2f,"
           "\"internalEnabled\":%s,\"externalEnabled\":%s},",
           sensorCalibration.internalOffset, sensorCalibration.externalOffset,
           sensorCalibration.internalEnabled ? "true" : "false",
           sensorCalibration.externalEnabled ? "true" : "false");
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk),
           "\"displaySchedule\":{\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,\"overrideMode\":%u,\"sensorDisplayMode\":%u,\"brightness\":%u},",
           displaySchedule.onHour, displaySchedule.onMinute, displaySchedule.offHour, displaySchedule.offMinute,
           displaySchedule.overrideMode, displaySchedule.sensorDisplayMode, displaySchedule.brightness);
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk), "\"emailConfig\":{\"enabled\":%s,\"senderAccount\":\"%s\",\"senderPassword\":\"%s\",\"recipient\":\"%s\"},",
           emailConfig.enabled ? "true" : "false", emailConfig.senderAccount, emailConfig.senderPassword, emailConfig.recipient);
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk), "\"dockerConfig\":{\"enabled\":%s},", dockerConfig.enabled ? "true" : "false");
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk), "\"authConfig\":{\"username\":\"%s\",\"password\":\"%s\"},", authConfig.username, authConfig.password);
  server.sendContent(chunk);

  const char* curApSsid = strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid;
  const char* curApPw = strlen(wifiConfig.apPassword) > 0 ? wifiConfig.apPassword : fallbackApPassword;
  snprintf(chunk, sizeof(chunk), "\"wifiConfig\":{\"ssid\":\"%s\",\"password\":\"%s\",\"apSsid\":\"%s\",\"apPassword\":\"%s\"},",
           wifiConfig.ssid, wifiConfig.password, curApSsid, curApPw);
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk), "\"themeConfig\":{\"isDarkMode\":%s},", themeConfig.isDarkMode ? "true" : "false");
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk), "\"ntpConfig\":{\"server\":\"%s\"},", ntpConfig.server);
  server.sendContent(chunk);

  snprintf(chunk, sizeof(chunk), "\"autoRebootConfig\":{\"enabled\":%s,\"hour\":%d,\"minute\":%d,\"days\":[%s,%s,%s,%s,%s,%s,%s]},",
           autoRebootConfig.enabled ? "true" : "false", autoRebootConfig.hour, autoRebootConfig.minute,
           autoRebootConfig.days[0] ? "true" : "false", autoRebootConfig.days[1] ? "true" : "false",
           autoRebootConfig.days[2] ? "true" : "false", autoRebootConfig.days[3] ? "true" : "false",
           autoRebootConfig.days[4] ? "true" : "false", autoRebootConfig.days[5] ? "true" : "false",
           autoRebootConfig.days[6] ? "true" : "false");
  server.sendContent(chunk);

  server.sendContent("\"allowedIPs\":[");
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    for (size_t i = 0; i < allowedIPCount; i++) {
      snprintf(chunk, sizeof(chunk), "%s{\"ip\":\"%s\",\"note\":\"%s\"}",
               (i > 0) ? "," : "", allowedIPs[i].ip, allowedIPs[i].note);
      server.sendContent(chunk);
    }
    xSemaphoreGive(configMutex);
  }
  server.sendContent("]}");
  server.sendContent("");  // Clean termination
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
    if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
      scheduleCount = 0;
      JsonArray scheds = doc["schedules"].as<JsonArray>();
      for (JsonObject sched : scheds) {
        if (scheduleCount >= MAX_SCHEDULES) break;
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
        schedules[scheduleCount++] = s;
      }
      xSemaphoreGive(configMutex);
      saveSchedulesToEEPROM();
    }
  }

  if (doc.containsKey("sensorCalibration")) {
    sensorCalibration.internalOffset = doc["sensorCalibration"]["internalOffset"] | 0.0f;
    sensorCalibration.externalOffset = doc["sensorCalibration"]["externalOffset"] | 0.0f;
    sensorCalibration.internalEnabled = doc["sensorCalibration"].containsKey("internalEnabled")
                                          ? (bool)doc["sensorCalibration"]["internalEnabled"]
                                          : true;
    sensorCalibration.externalEnabled = doc["sensorCalibration"].containsKey("externalEnabled")
                                          ? (bool)doc["sensorCalibration"]["externalEnabled"]
                                          : true;
    saveCalibrationSettings();
  }

  if (doc.containsKey("displaySchedule")) {
    displaySchedule.magic = 0xDA;
    displaySchedule.onHour = doc["displaySchedule"]["onHour"];
    displaySchedule.onMinute = doc["displaySchedule"]["onMinute"];
    displaySchedule.offHour = doc["displaySchedule"]["offHour"];
    displaySchedule.offMinute = doc["displaySchedule"]["offMinute"];
    displaySchedule.overrideMode = doc["displaySchedule"]["overrideMode"];
    int sm = doc["displaySchedule"].containsKey("sensorDisplayMode") ? doc["displaySchedule"]["sensorDisplayMode"].as<int>() : 0;
    displaySchedule.sensorDisplayMode = (uint8_t)((sm >= 0 && sm <= 3) ? sm : 0);
    int br = doc["displaySchedule"].containsKey("brightness") ? doc["displaySchedule"]["brightness"].as<int>() : 100;
    if (br < 10 || br > 100) br = 100;
    br = ((br + 5) / 10) * 10;
    displaySchedule.brightness = (uint8_t)constrain(br, 10, 100);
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
    if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
      allowedIPCount = 0;
      JsonArray array = doc["allowedIPs"].as<JsonArray>();
      for (JsonObject obj : array) {
        if (allowedIPCount >= MAX_ALLOWED_IPS) break;
        AllowedIP allowedIp;
        strlcpy(allowedIp.ip, obj["ip"] | "", sizeof(allowedIp.ip));
        strlcpy(allowedIp.note, obj["note"] | "", sizeof(allowedIp.note));
        allowedIPs[allowedIPCount++] = allowedIp;
      }
      xSemaphoreGive(configMutex);
      saveIpAllowlistToEEPROM();
    }
  }

  storeLogEntry("Configuration completely restored from backup");
  server.send(200, "application/json", "{\"status\":\"success\"}");
  delay(500);
  bootCrashCount = 0;
  ESP.restart();
}

void handleTime() {
  struct tm t;
  if (!getRTCTime(&t)) {
    server.sendHeader("Connection", "close");
    server.send(503, "text/plain", "Time not synced");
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
        if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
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
  attemptTimeSyncNonBlocking();
  uint16_t errors = 0;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    errors = sysState.activeErrors;
    xSemaphoreGive(stateMutex);
  }
  if (!(errors & ERR_NTP)) {
    server.send(200, "application/json", "{\"status\":\"success\"}");
  } else {
    server.send(500, "application/json", "{\"error\":\"Failed to sync with NTP server\"}");
  }
}

// Zero-heap streaming schedules response
void handleGetSchedules() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "");
  server.sendContent("[");

  char buf[200];
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    for (size_t i = 0; i < scheduleCount; i++) {
      const Schedule& s = schedules[i];
      snprintf(buf, sizeof(buf),
               "%s{\"id\":%u,\"relay\":%d,\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,\"enabled\":%s,\"daysOfWeek\":[%s,%s,%s,%s,%s,%s,%s]}",
               (i > 0) ? "," : "", (unsigned int)i, s.relayNumber, s.onHour, s.onMinute, s.offHour, s.offMinute,
               s.enabled ? "true" : "false",
               s.daysOfWeek[0] ? "true" : "false", s.daysOfWeek[1] ? "true" : "false",
               s.daysOfWeek[2] ? "true" : "false", s.daysOfWeek[3] ? "true" : "false",
               s.daysOfWeek[4] ? "true" : "false", s.daysOfWeek[5] ? "true" : "false",
               s.daysOfWeek[6] ? "true" : "false");
      server.sendContent(buf);
    }
    xSemaphoreGive(configMutex);
  }

  server.sendContent("]");
  server.sendContent("");  // Clean termination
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

      if (scheduleCount >= MAX_SCHEDULES) {
        server.send(400, "application/json", "{\"error\":\"Maximum schedule limit reached\"}");
        return;
      }

      Schedule newSchedule;
      newSchedule.id = scheduleCount;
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
      if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        for (size_t i = 0; i < scheduleCount; i++) {
          const Schedule& existing = schedules[i];
          if (existing.relayNumber == newSchedule.relayNumber && existing.enabled) {
            bool shareDay = false;
            for (int d = 0; d < 7; d++) {
              if (newSchedule.daysOfWeek[d] && existing.daysOfWeek[d]) {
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

        if (!conflict) {
          schedules[scheduleCount++] = newSchedule;
        }
        xSemaphoreGive(configMutex);
      }

      if (conflict) {
        server.send(409, "application/json", "{\"error\":\"Schedule conflict detected\"}");
        char cBuf[64];
        snprintf(cBuf, sizeof(cBuf), "Schedule conflict detected for relay %d", newSchedule.relayNumber);
        storeLogEntry(cBuf);
        return;
      }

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
      if (id < 0 || id >= (int)scheduleCount) {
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
      if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        for (size_t i = 0; i < scheduleCount; i++) {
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

        if (!conflict) {
          schedules[id] = updatedSchedule;
        }
        xSemaphoreGive(configMutex);
      }

      if (conflict) {
        server.send(409, "application/json", "{\"error\":\"Schedule conflict detected\"}");
        return;
      }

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
    if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (id >= 0 && id < (int)scheduleCount) {
        for (size_t i = id; i + 1 < scheduleCount; i++) {
          schedules[i] = schedules[i + 1];
        }
        scheduleCount--;
        xSemaphoreGive(configMutex);
        saveSchedulesToEEPROM();
        storeLogEntry("Schedule deleted successfully");
        server.send(200, "application/json", "{\"status\":\"success\"}");
        requestWsBroadcast();
        return;
      }
      xSemaphoreGive(configMutex);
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
      if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        if (id >= 0 && id < (int)scheduleCount) {
          schedules[id].enabled = enabled;
          xSemaphoreGive(configMutex);
          saveSchedulesToEEPROM();
          char buf[64];
          snprintf(buf, sizeof(buf), "Schedule ID %d %s", id, enabled ? "activated." : "deactivated.");
          storeLogEntry(buf);
          server.send(200, "application/json", "{\"status\":\"success\"}");
          requestWsBroadcast();
          return;
        }
        xSemaphoreGive(configMutex);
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

  char json[320];
  snprintf(json, sizeof(json),
           "{\"1\":%s,\"2\":%s,\"3\":%s,"
           "\"temperature\":%.1f,"
           "\"feedingModeActive\":%s,\"feedingModeTimeRemaining\":%ld,"
           "\"externalTemperature\":%.1f,"
           "\"internalEnabled\":%s,\"externalEnabled\":%s}",
           (s.relay1State || s.overrideRelay1) ? "true" : "false",
           (s.relay2State || s.overrideRelay2) ? "true" : "false",
           (s.relay3State || s.overrideRelay1) ? "true" : "false",
           s.waterTemp,
           s.feedingModeActive ? "true" : "false",
           timeRemaining,
           s.externalTemp,
           sensorCalibration.internalEnabled ? "true" : "false",
           sensorCalibration.externalEnabled ? "true" : "false");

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
  uint16_t active = 0, ack = 0;
  bool synced = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    active = sysState.activeErrors;
    ack = sysState.acknowledgedErrors;
    synced = sysState.validTimeSync;
    xSemaphoreGive(stateMutex);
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

// Zero-heap streaming temporary schedules response
void handleGetTemporarySchedules() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "");
  server.sendContent("[");

  char buf[180];
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    for (size_t i = 0; i < tempScheduleCount; i++) {
      const TemporarySchedule& s = temporarySchedules[i];
      snprintf(buf, sizeof(buf),
               "%s{\"id\":%d,\"relay\":%d,\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,"
               "\"hasOnTime\":%s,\"hasOffTime\":%s,\"enabled\":%s}",
               (i > 0) ? "," : "", s.id, s.relayNumber, s.onHour, s.onMinute, s.offHour, s.offMinute,
               s.hasOnTime ? "true" : "false", s.hasOffTime ? "true" : "false",
               s.enabled ? "true" : "false");
      server.sendContent(buf);
    }
    xSemaphoreGive(configMutex);
  }

  server.sendContent("]");
  server.sendContent("");  // Clean termination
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
      if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        int existingCount = 0;
        for (size_t i = 0; i < tempScheduleCount; i++) {
          if (temporarySchedules[i].relayNumber == relayNumber) existingCount++;
        }
        if (existingCount >= 2 || tempScheduleCount >= MAX_TEMP_SCHEDULES) {
          xSemaphoreGive(configMutex);
          server.send(400, "application/json", "{\"error\":\"Maximum 2 temporary schedules allowed per relay\"}");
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
          xSemaphoreGive(configMutex);
          server.send(400, "application/json", "{\"error\":\"Must provide at least start time or end time\"}");
          return;
        }

        temporarySchedules[tempScheduleCount++] = newSchedule;
        xSemaphoreGive(configMutex);

        char ret[64];
        snprintf(ret, sizeof(ret), "{\"status\":\"success\",\"id\":%d}", newSchedule.id);
        server.send(200, "application/json", ret);

        char logMsg[96];
        snprintf(logMsg, sizeof(logMsg), "Temporary schedule added for relay %d", newSchedule.relayNumber);
        storeLogEntry(logMsg);
        return;
      }
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleDeleteTemporarySchedule() {
  if (server.hasArg("id")) {
    int id = server.arg("id").toInt();
    if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      for (size_t i = 0; i < tempScheduleCount; i++) {
        if (temporarySchedules[i].id == id) {
          for (size_t j = i; j + 1 < tempScheduleCount; j++) {
            temporarySchedules[j] = temporarySchedules[j + 1];
          }
          tempScheduleCount--;
          xSemaphoreGive(configMutex);
          storeLogEntry("Temporary schedule deleted successfully");
          server.send(200, "application/json", "{\"status\":\"success\"}");
          return;
        }
      }
      xSemaphoreGive(configMutex);
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid schedule ID\"}");
}

void handleGetCalibrationSettings() {
  char buf[160];
  snprintf(buf, sizeof(buf),
           "{\"internalOffset\":%.2f,\"externalOffset\":%.2f,\"internalEnabled\":%s,\"externalEnabled\":%s}",
           sensorCalibration.internalOffset, sensorCalibration.externalOffset,
           sensorCalibration.internalEnabled ? "true" : "false",
           sensorCalibration.externalEnabled ? "true" : "false");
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
      bool intEn = doc.containsKey("internalEnabled") ? (bool)doc["internalEnabled"] : sensorCalibration.internalEnabled;
      bool extEn = doc.containsKey("externalEnabled") ? (bool)doc["externalEnabled"] : sensorCalibration.externalEnabled;

      if (intOff >= -10.0f && intOff <= 10.0f && extOff >= -10.0f && extOff <= 10.0f) {
        bool wasIntEn = sensorCalibration.internalEnabled;
        bool wasExtEn = sensorCalibration.externalEnabled;

        sensorCalibration.internalOffset = intOff;
        sensorCalibration.externalOffset = extOff;
        sensorCalibration.internalEnabled = intEn;
        sensorCalibration.externalEnabled = extEn;
        saveCalibrationSettings();

        if (!intEn) {
          waterPoller.state = DS_IDLE;
          waterPoller.consecutiveFailures = 0;
          waterPoller.forcePoll = false;
        } else if (!wasIntEn) {
          waterPoller.forcePoll = true;
        }

        if (!extEn) {
          ambientPoller.state = DS_IDLE;
          ambientPoller.consecutiveFailures = 0;
          ambientPoller.forcePoll = false;
        } else if (!wasExtEn) {
          ambientPoller.forcePoll = true;
        }

        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          if (!intEn) {
            sysState.activeErrors &= ~ERR_TEMP_INT;
            sysState.acknowledgedErrors &= ~ERR_TEMP_INT;
          }
          if (!extEn) {
            sysState.activeErrors &= ~ERR_TEMP_EXT;
            sysState.acknowledgedErrors &= ~ERR_TEMP_EXT;
          }
          if (intEn && sysState.internalRaw != 0.0f) {
            sysState.waterTemp = sysState.internalRaw + intOff;
          }
          if (extEn && sysState.externalRaw != 0.0f) {
            sysState.externalTemp = sysState.externalRaw + extOff;
          }
          xSemaphoreGive(stateMutex);
        }

        requestWsBroadcast();
        requestOledUpdate();

        server.send(200, "application/json", "{\"status\":\"success\"}");
        char lBuf[96];
        snprintf(lBuf, sizeof(lBuf), "Sensor control updated: Int=%.2f (%s), Ext=%.2f (%s)",
                 intOff, intEn ? "ON" : "OFF", extOff, extEn ? "ON" : "OFF");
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
  float intRaw = 0.0f, extRaw = 0.0f;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    intRaw = sysState.internalRaw;
    extRaw = sysState.externalRaw;
    xSemaphoreGive(stateMutex);
  }

  char buf[160];
  snprintf(buf, sizeof(buf),
           "{\"internalRaw\":%.2f,\"externalRaw\":%.2f,\"internalEnabled\":%s,\"externalEnabled\":%s}",
           intRaw, extRaw,
           sensorCalibration.internalEnabled ? "true" : "false",
           sensorCalibration.externalEnabled ? "true" : "false");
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
  bool dispOn = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    dispOn = sysState.oledPhysicalState;
    xSemaphoreGive(stateMutex);
  }

  char buf[224];
  snprintf(buf, sizeof(buf),
           "{\"onHour\":%d,\"onMinute\":%d,\"offHour\":%d,\"offMinute\":%d,"
           "\"overrideMode\":%u,\"sensorDisplayMode\":%u,\"brightness\":%u,\"enabled\":%s,\"displayOn\":%s}",
           displaySchedule.onHour, displaySchedule.onMinute, displaySchedule.offHour, displaySchedule.offMinute,
           displaySchedule.overrideMode, displaySchedule.sensorDisplayMode, displaySchedule.brightness,
           displaySchedule.enabled ? "true" : "false",
           dispOn ? "true" : "false");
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

  bool hasOverride = doc.containsKey("overrideMode");
  bool hasSensorMode = doc.containsKey("sensorDisplayMode");
  bool hasBrightness = doc.containsKey("brightness");
  if (hasOverride || hasSensorMode || hasBrightness) {
    if (hasOverride) {
      int om = doc["overrideMode"].as<int>();
      if (om < 0 || om > 2) {
        server.send(400, "application/json", "{\"error\":\"overrideMode must be 0, 1 or 2\"}");
        return;
      }
      displaySchedule.overrideMode = (uint8_t)om;
      if (om == 0) displaySchedule.enabled = true;
      char obuf[64];
      snprintf(obuf, sizeof(obuf), "Display power override mode set to %d", om);
      storeLogEntry(obuf);
    }
    if (hasSensorMode) {
      int sm = doc["sensorDisplayMode"].as<int>();
      if (sm < 0 || sm > 3) {
        server.send(400, "application/json", "{\"error\":\"sensorDisplayMode must be 0, 1, 2 or 3\"}");
        return;
      }
      displaySchedule.sensorDisplayMode = (uint8_t)sm;
      char sbuf[64];
      snprintf(sbuf, sizeof(sbuf), "Display sensor layout mode set to %d", sm);
      storeLogEntry(sbuf);
    }
    if (hasBrightness) {
      int br = doc["brightness"].as<int>();
      if (br < 10 || br > 100 || (br % 10) != 0) {
        server.send(400, "application/json", "{\"error\":\"brightness must be 10..100 in steps of 10\"}");
        return;
      }
      displaySchedule.brightness = (uint8_t)br;
      char bbuf[64];
      snprintf(bbuf, sizeof(bbuf), "Display brightness set to %d%%", br);
      storeLogEntry(bbuf);
    }
    saveDisplaySchedule();
    applyOledSchedule();
    requestOledUpdate();
    server.send(200, "application/json", "{\"status\":\"success\"}");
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

// Zero-heap streaming IP allowlist response
void handleGetIpAllowlist() {
  if (!checkAuthentication()) return;
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "");
  server.sendContent("[");

  char buf[96];
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    for (size_t i = 0; i < allowedIPCount; i++) {
      snprintf(buf, sizeof(buf), "%s{\"ip\":\"%s\",\"note\":\"%s\"}",
               (i > 0) ? "," : "", allowedIPs[i].ip, allowedIPs[i].note);
      server.sendContent(buf);
    }
    xSemaphoreGive(configMutex);
  }

  server.sendContent("]");
  server.sendContent("");  // Clean termination
}

void handleSaveIpAllowlist() {
  if (!checkAuthentication()) return;
  if (server.hasArg("plain")) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (!error && doc.is<JsonArray>()) {
      if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        allowedIPCount = 0;
        JsonArray array = doc.as<JsonArray>();
        for (JsonObject obj : array) {
          if (allowedIPCount >= MAX_ALLOWED_IPS) break;
          AllowedIP allowedIp;
          strlcpy(allowedIp.ip, obj["ip"] | "", sizeof(allowedIp.ip));
          strlcpy(allowedIp.note, obj["note"] | "", sizeof(allowedIp.note));
          allowedIPs[allowedIPCount++] = allowedIp;
        }
        xSemaphoreGive(configMutex);
        saveIpAllowlistToEEPROM();
        server.send(200, "application/json", "{\"success\":true}");
        storeLogEntry("IP Allowlist updated");
        return;
      }
    }
  }
  server.send(400, "application/json", "{\"error\":\"Invalid request\"}");
}

void handleWifiConfigPage() {
  if (!checkAuthentication()) return;
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", wifiConfigPage);
}

// Clean Wi-Fi Scan (Streams results & deletes scan memory to prevent leak)
void handleWifiScan() {
  if (!checkAuthentication()) return;
  int n = WiFi.scanNetworks(false, false);

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "");
  server.sendContent("[");

  char buf[96];
  for (int i = 0; i < n; ++i) {
    snprintf(buf, sizeof(buf), "%s{\"ssid\":\"%s\",\"rssi\":%d}",
             (i > 0) ? "," : "", WiFi.SSID(i).c_str(), WiFi.RSSI(i));
    server.sendContent(buf);
  }

  server.sendContent("]");
  server.sendContent("");  // Clean termination
  WiFi.scanDelete();       // Free internal scan list from heap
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
  attemptTimeSyncNonBlocking();
  server.send(200, "application/json", "{\"success\":true}");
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
  while (millis() - startMs < 2000) {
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
  bool pending = false;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    pending = sysState.pendingScheduledUpdate;
    xSemaphoreGive(stateMutex);
  }
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"pendingUpdate\":%s}", pending ? "true" : "false");
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", buf);
}

void handleRollback() {
  if (!checkAuthentication()) return;
  if (Update.canRollBack()) {
    if (Update.rollBack()) {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        sysState.pendingScheduledUpdate = false;
        xSemaphoreGive(stateMutex);
      }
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

  char json[416];
  snprintf(json, sizeof(json),
           "{\"internal_c\":%.2f,\"external_c\":%.2f,"
           "\"internal_enabled\":%s,\"external_enabled\":%s,"
           "\"relay1\":%s,\"relay2\":%s,\"relay3\":%s,"
           "\"override1\":%s,\"override2\":%s,"
           "\"active_errors\":%u,\"acknowledged_errors\":%u,"
           "\"time_synced\":%s,\"timestamp\":%s}",
           s.waterTemp, s.externalTemp,
           sensorCalibration.internalEnabled ? "true" : "false",
           sensorCalibration.externalEnabled ? "true" : "false",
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

  // Safe brownout mask
  CLEAR_PERI_REG_MASK(RTC_CNTL_BROWN_OUT_REG, RTC_CNTL_BROWN_OUT_ENA);

  // Initialize FreeRTOS Task Watchdog (20s timeout)
  const esp_task_wdt_config_t wdt_config = {
    .timeout_ms = 20000,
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
  configMutex = xSemaphoreCreateMutex();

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
    while (millis() - wifiStartTime < 10000) {
      resetWatchdog();
      if (WiFi.status() == WL_CONNECTED) {
        storeLogEntry("Connected to WiFi");
        attemptTimeSyncNonBlocking();
        break;
      }
      delay(200);
    }
    if (WiFi.status() != WL_CONNECTED) {
      storeLogEntry("WiFi connecting in background...");
      sysState.activeErrors |= ERR_WIFI;
    }
  } else {
    storeLogEntry("No WiFi config found. Starting AP mode only.");
  }

  // Sensors Setup
  sensors.begin();
  sensors.setWaitForConversion(false);
  externalSensors.begin();
  externalSensors.setWaitForConversion(false);

  // I2C Bus Clean & Init with Fast Mode 400kHz
  recoverI2CBus();

  // OLED Init
  if (!display.begin(0x3C, true)) {
    storeLogEntry("OLED init failed");
  } else {
    display.clearDisplay();
    display.setContrast(oledContrastForPercent(displaySchedule.brightness));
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
    syncFromRTC();
  }

  // Initial sensor conversion wait to avoid 85.0°C scratchpad read
  if (sensorCalibration.internalEnabled || sensorCalibration.externalEnabled) {
    if (sensorCalibration.internalEnabled) sensors.requestTemperatures();
    if (sensorCalibration.externalEnabled) externalSensors.requestTemperatures();
    delay(750);
    if (sensorCalibration.internalEnabled) {
      float initialTemp = sensors.getTempCByIndex(0);
      if (isValidDs18b20Temp(initialTemp)) {
        sysState.waterTemp = initialTemp + sensorCalibration.internalOffset;
        sysState.internalRaw = initialTemp;
      }
    }
    if (sensorCalibration.externalEnabled) {
      float initialExtTemp = externalSensors.getTempCByIndex(0);
      if (isValidDs18b20Temp(initialExtTemp)) {
        sysState.externalTemp = initialExtTemp + sensorCalibration.externalOffset;
        sysState.externalRaw = initialExtTemp;
      }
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

  // OTA firmware upload with safe-mode isolation
  server.on(
    "/update", HTTP_POST, []() {
      server.sendHeader("Connection", "close");
      server.send(200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
      if (!Update.hasError()) {
        if (server.hasArg("schedule") && server.arg("schedule") == "true") {
          if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            sysState.pendingScheduledUpdate = true;
            xSemaphoreGive(stateMutex);
          }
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
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.otaInProgress = true;
          xSemaphoreGive(stateMutex);
        }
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
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.otaInProgress = false;
          xSemaphoreGive(stateMutex);
        }
      }
    });

  server.begin();

  // Collector API server (Port 82)
  apiServer.on("/api/status", HTTP_GET, handleApiStatus);
  apiServer.on("/api/logs", HTTP_GET, handleApiLogs);
  apiServer.on("/api/ping", HTTP_GET, handleApiPing);
  apiServer.on("/api/errors/clear", HTTP_POST, handleApiClearError);
  apiServer.begin();

  // WebSockets server
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);

  // Pin FreeRTOS tasks to cores cleanly:
  // Core 0: Sensor polling, AP DNS, RTC sync, Email worker
  xTaskCreatePinnedToCore(
    sensorAndBackgroundLoop,
    "sensorTask",
    8192,
    NULL,
    1,
    &sensorTaskHandle,
    0);

  // Core 1: User WebServer, Collector ApiServer, WebSockets, Schedules, Switches, OLED
  xTaskCreatePinnedToCore(
    mainControlLoop,
    "controlTask",
    10240,
    NULL,
    1,
    &controlTaskHandle,
    1);
}

// Unused Arduino default loop
void loop() {
  esp_task_wdt_delete(NULL);
  vTaskDelete(NULL);
}

// --- Core 0: Sensor & Background Worker Loop ---
void sensorAndBackgroundLoop(void* parameter) {
  esp_task_wdt_add(NULL);
  unsigned long lastEmailAttempt = 0;
  const unsigned long EMAIL_RETRY_INTERVAL = 30000;
  unsigned long lastFsFlush = 0;

  for (;;) {
    resetWatchdog();

    if (bootCrashCount > 0 && millis() > 60000) {
      bootCrashCount = 0;
    }

    // Process AP DNS requests
    bool apActive = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      apActive = sysState.isApActive;
      xSemaphoreGive(stateMutex);
    }
    if (apActive) {
      dnsServer.processNextRequest();
    }

    // Non-blocking sensor polling
    pollSensorsNonBlocking();

    // Periodic LittleFS log flush (every 60s if dirty)
    if (millis() - lastFsFlush >= 60000) {
      flushLogsToFs();
      lastFsFlush = millis();
    }

    // WiFi Reconnection Management
    if (WiFi.status() != WL_CONNECTED) {
      pendingApShutdown = false;
      uint16_t curActiveErr = 0, curAckErr = 0;
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        curActiveErr = sysState.activeErrors;
        curAckErr = sysState.acknowledgedErrors;
        if (!(curActiveErr & ERR_WIFI) && !(curAckErr & ERR_WIFI)) {
          sysState.activeErrors |= ERR_WIFI;
        }
        xSemaphoreGive(stateMutex);
      }

      if (!(curActiveErr & ERR_WIFI) && !(curAckErr & ERR_WIFI)) {
        storeLogEntry("WiFi disconnected");
      }

      if (!apActive) {
        WiFi.mode(WIFI_AP_STA);
        WiFi.setSleep(false);
        const char* curApSsid = strlen(wifiConfig.apSsid) > 0 ? wifiConfig.apSsid : fallbackApSsid;
        const char* curApPw = strlen(wifiConfig.apPassword) > 0 ? wifiConfig.apPassword : fallbackApPassword;
        WiFi.softAP(curApSsid, curApPw);
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          sysState.isApActive = true;
          xSemaphoreGive(stateMutex);
        }
        dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());
        storeLogEntry("Fallback AP started");
      }

      if (millis() - lastWifiConnectAttempt >= WIFI_RECONNECT_INTERVAL) {
        bool otaActive = false;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          otaActive = sysState.otaInProgress;
          xSemaphoreGive(stateMutex);
        }
        if (!otaActive && strlen(wifiConfig.ssid) > 0) {
          WiFi.disconnect();
          WiFi.begin(wifiConfig.ssid, wifiConfig.password);
        }
        lastWifiConnectAttempt = millis();
      }
    } else {
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if ((sysState.activeErrors & ERR_WIFI) || (sysState.acknowledgedErrors & ERR_WIFI)) {
          sysState.activeErrors &= ~ERR_WIFI;
          sysState.acknowledgedErrors &= ~ERR_WIFI;
          storeLogEntry("WiFi reconnected");
        }
        xSemaphoreGive(stateMutex);
      }

      if (apActive) {
        if (!pendingApShutdown) {
          pendingApShutdown = true;
          apShutdownTime = millis() + 15000;
        } else if (millis() > apShutdownTime) {
          WiFi.softAPdisconnect(true);
          WiFi.mode(WIFI_STA);
          WiFi.setSleep(false);
          if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            sysState.isApActive = false;
            xSemaphoreGive(stateMutex);
          }
          pendingApShutdown = false;
          dnsServer.stop();
          storeLogEntry("Fallback AP stopped");
        }
      }
    }

    // NTP Retry & Hourly RTC drift sync
    bool timeSynced = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      timeSynced = sysState.validTimeSync;
      xSemaphoreGive(stateMutex);
    }

    if (!timeSynced) {
      if (millis() - lastNtpRetry >= NTP_RETRY_INTERVAL) {
        lastNtpRetry = millis();
        attemptTimeSyncNonBlocking();
      }
    } else {
      if (millis() - lastRtcSyncCheck >= RTC_SYNC_INTERVAL) {
        lastRtcSyncCheck = millis();
        syncFromRTC();
      }
    }

    // Email Dispatch (Non-blocking queue execution)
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

    if (emailRequestPending && (currentTime - lastEmailAttempt > EMAIL_RETRY_INTERVAL)) {
      lastEmailAttempt = currentTime;
      emailRequestPending = false;
      sendEmailWithLogs(pendingEmailTrigger);
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// --- Core 1: Control, Networking & UI Loop ---
void mainControlLoop(void* parameter) {
  esp_task_wdt_add(NULL);
  unsigned long lastLEDUpdate = 0;
  unsigned long lastSecondCheck = 0;
  unsigned long lastOledBlinkTime = 0;
  unsigned long lastOledScheduleCheck = 0;

  for (;;) {
    server.handleClient();
    apiServer.handleClient();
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
      uint16_t activeErr = 0;
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        activeErr = sysState.activeErrors;
        xSemaphoreGive(stateMutex);
      }
      if ((activeErr & ERR_TEMP_INT) || (activeErr & ERR_TEMP_EXT)) {
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          sysState.oledBlinkState = !sysState.oledBlinkState;
          xSemaphoreGive(stateMutex);
        }
        updateOLED(false);
      }
      lastOledBlinkTime = millis();
    }

    // Perform requested OLED update on Core 1
    if (oledUpdatePending) {
      oledUpdatePending = false;
      updateOLED(false);
    }

    // Perform WebSocket broadcast safely on Core 1
    if (wsBroadcastPending) {
      wsBroadcastPending = false;
      broadcastRelayStates();
    }

    // Check OLED operating schedule (every 10s)
    if (millis() - lastOledScheduleCheck >= 10000) {
      applyOledSchedule();
      lastOledScheduleCheck = millis();
    }

    // Feeding Mode Countdown Check
    bool feedingActive = false;
    unsigned long feedingEnd = 0;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      feedingActive = sysState.feedingModeActive;
      feedingEnd = sysState.feedingModeEndTime;
      xSemaphoreGive(stateMutex);
    }

    if (feedingActive && millis() >= feedingEnd) {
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

      bool timeSync = false;
      if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        timeSync = sysState.validTimeSync;
        xSemaphoreGive(stateMutex);
      }

      if (timeSync) {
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
              attemptTimeSyncNonBlocking();
            }

            bool schedUpdate = false;
            if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
              schedUpdate = sysState.pendingScheduledUpdate;
              xSemaphoreGive(stateMutex);
            }

            if (schedUpdate) {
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

      // Startup Schedule Reconciliation
      if (!hasLaunchedSchedules && timeSync) {
        checkScheduleslaunch();
        storeLogEntry("Startup Schedule Check Success");
        hasLaunchedSchedules = true;
        startupemail = false;
      }
    }

    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
