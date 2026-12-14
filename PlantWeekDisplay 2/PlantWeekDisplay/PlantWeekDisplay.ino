#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_NeoPixel.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_seesaw.h>
#include <BH1750.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include "PlantWebPage.h"
#include <algorithm>
#include <ctype.h>
#include <sys/time.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#if ARDUINO_USB_CDC_ON_BOOT && !ARDUINO_USB_MODE
#include <USB.h>
#endif

constexpr int SDA_PIN = 4;
constexpr int SCL_PIN = 5;
constexpr int BUZZER_PIN = 7;
constexpr int SERVO_PIN = 6;
constexpr int STRIP_PIN = 9;
constexpr char WEB_WIFI_NAME[] = "PlantWeek";
constexpr char WEB_WIFI_PASSWORD[] = "PlantWeek2026";
WebServer webServer(80);
bool webReady = false;
uint32_t historyRevision = 0;
bool archiveWriteOk = true;
bool sleepRequested = false;
bool armSampleWakeup();
bool armTouchWakeup();
constexpr uint32_t STARTUP_WINDOW_MS = 45000;
uint32_t idleSince = 0;
uint32_t nextSleepAttempt = 0;
constexpr int WEEK_DAYS = 7;
constexpr int STORED_DAYS = WEEK_DAYS + 1;  // Seven completed days plus today.
constexpr uint8_t STRIP_TEST_BRIGHTNESS = 16;
constexpr uint32_t STRIP_TEST_STEP_MS = 650;
constexpr uint32_t SERVO_TEST_STEP_MS = 650;
constexpr uint16_t SERVO_TEST_US[] = {1500, 1433, 1567, 1500};
constexpr uint8_t BATTERY_LED_TEST = 1;
constexpr uint8_t BATTERY_SERVO_TEST = 2;
constexpr uint8_t BATTERY_APP = 3;
constexpr uint8_t BATTERY_DEMO = 4;
constexpr uint8_t BATTERY_PROJECT_TEST = 5;
constexpr char BATTERY_TEST_KEY[] = "bat-test";
constexpr uint16_t SERVO_CENTER_US = 1500;
constexpr uint16_t SERVO_STANDARD_MIN_US = 1000;
constexpr uint16_t SERVO_STANDARD_MAX_US = 2000;
constexpr uint16_t SERVO_CAL_MIN_US = 800;
constexpr uint16_t SERVO_CAL_MAX_US = 2250;
constexpr uint16_t SERVO_EXTENDED_STEP_US = 50;
constexpr char SERVO_CAL_KEY[] = "health-dial-cal";
constexpr int DIAL_SLOTS = 7;
constexpr int DIAL_CENTER_SLOT = DIAL_SLOTS / 2;
constexpr int DIAL_BAD = 6;
constexpr int DIAL_WATCH = DIAL_CENTER_SLOT;
constexpr int DIAL_GOOD = 0;
constexpr int HEALTH_BAD_BELOW = 40;
constexpr int HEALTH_GOOD_AT = 70;
constexpr float TEMP_WARNING_MARGIN_C = 3.0f;
constexpr uint16_t DEFAULT_DRY_REFERENCE = 612;
constexpr uint16_t DEFAULT_MOIST_REFERENCE = 700;
constexpr int WET_SOIL_LEVEL = 85;  // On the relative scale for this probe and soil.
constexpr int WATERING_RISE = 20;
constexpr uint32_t WET_WARNING_SECONDS = 24 * 3600;
constexpr uint32_t MAX_SAMPLE_GAP_SECONDS = 90 * 60;
constexpr uint32_t RECENT_WATERING_SECONDS = 2 * 3600;
constexpr int DEMO_DIAL_SCORE = 65;
constexpr uint16_t DIAL_SLEW_STEP_US = 10;
constexpr uint32_t DIAL_STEP_MS = 20;
constexpr int DIAL_TEST_SLOTS[] = {DIAL_GOOD, DIAL_WATCH, DIAL_BAD};
constexpr size_t DIAL_TEST_STEPS = sizeof(DIAL_TEST_SLOTS) / sizeof(DIAL_TEST_SLOTS[0]) + 2;
constexpr uint32_t PROJECT_TOUCH_MS = 12000;
constexpr char TIME_ZONE[] = "GMT0BST,M3.5.0/1,M10.5.0";
constexpr uint32_t LOG_INTERVAL_SECONDS = 60 * 60;
constexpr int MAX_DAILY_SAMPLES = 100;  // Includes a 25-hour UK clock-change day.
constexpr uint16_t MAX_UNDATED_SAMPLES = 100;
constexpr uint32_t OFFLINE_TIME_MASK = (1UL << 20) - 1;
constexpr long SECONDS_PER_DAY = 86400;
constexpr uint8_t SOIL_ADDRESS = 0x36;
constexpr uint8_t LIGHT_ADDRESSES[] = {0x23, 0x5C};
constexpr uint32_t SENSOR_SAMPLE_MS = 1000;
constexpr int MIN_CALIBRATION_SPAN = 20;
constexpr uint8_t TOUCH_PIN = 8;
constexpr uint32_t TOUCH_PRESS_THRESHOLD = 80000;
// ESP32-S3 sleep thresholds are relative to the RTC touch benchmark.
constexpr uint32_t TOUCH_WAKE_DELTA = 5000;
constexpr uint32_t TOUCH_RELEASE_THRESHOLD = 65000;
constexpr uint32_t TOUCH_SAMPLE_MS = 20;
constexpr uint8_t TOUCH_STABLE_SAMPLES = 3;

constexpr uint32_t FACE_MS = 4000;
constexpr uint32_t VALUES_MS = 180000;
constexpr uint32_t FRAME_MS = 75;
constexpr uint32_t SLIDE_STEP_MS = 30;

// Use the library's normal 400 kHz OLED transfers and restore 100 kHz after.
Adafruit_SSD1306 oled(128, 64, &Wire, -1, 400000UL, 100000UL);
Adafruit_seesaw soil(&Wire);
BH1750 light;
Adafruit_NeoPixel strip(STORED_DAYS, STRIP_PIN, NEO_GRB + NEO_KHZ800);
Preferences storage;

enum class Mood { Happy, Thirsty, Neutral };
enum class Page { Sleep, Face, Values };
enum class SoilState { NoReading, Calibrate, Dry, MoistEnough };
enum class ProjectTest { Idle, Oled, Strip, Servo, Buzzer, Touch };
SoilState soilState();

struct LegacyDayReadings {
  uint32_t day;
  uint32_t lastBucket;
  uint16_t count;
  uint16_t samples[MAX_DAILY_SAMPLES];
};

struct ServoCalibration {
  uint16_t left;
  uint16_t middle;
  uint16_t right;
};
bool validServoCalibration(const ServoCalibration &cal);
void applyServoCalibration(const ServoCalibration &cal);

struct SensorSample {
  uint32_t stamp;
  float lux;
  int16_t probeTenths;
  uint16_t soil;
};
SensorSample currentSample(uint32_t stamp);
void formatSampleCsv(const SensorSample &sample, uint32_t day, char *buffer, size_t size);

struct DayReadings {
  uint32_t day;
  uint32_t lastBucket;
  uint16_t count;
  SensorSample samples[MAX_DAILY_SAMPLES];
};

struct UndatedReadings {
  uint16_t count;
  uint16_t next;
  SensorSample samples[MAX_UNDATED_SAMPLES];
};

struct SoundCue {
  uint16_t startMs;
  uint16_t durationMs;
  uint16_t fromHz;
  uint16_t toHz;
};

constexpr SoundCue HAPPY_SOUND[] = {
  {   0,  85, 1319, 1568 },
  { 120,  90, 1760, 1760 },
  { 245,  95, 2093, 2093 },
  { 375, 120, 2637, 2637 },
  { 550, 100, 2093, 2093 },
  { 700, 200, 2349, 3136 },
};

constexpr SoundCue THIRSTY_SOUND[] = {
  {   0, 110, 1319, 1760 },
  { 155, 140, 1397, 1865 },
  { 405, 110, 1976, 1661 },
  { 555, 280, 1760, 1047 },
};

constexpr SoundCue NEUTRAL_SOUND[] = {
  {   0, 105, 1319, 1319 },
  { 155, 155, 1568, 1479 },
};

Mood mood = Mood::Happy;
Page displayedPage = Page::Sleep;
bool awake = false;
bool touchHeld = false;
bool oledReady = false;
bool buzzerReady = false;
bool soilReady = false;
uint8_t lightAddress = 0;
bool soilValid = false;
uint16_t soilRaw = 0;
uint16_t dryReference = DEFAULT_DRY_REFERENCE;
uint16_t moistReference = DEFAULT_MOIST_REFERENCE;
float probeTemperature = NAN;
struct PlantTargets {
  float minTemp;
  float maxTemp;
  uint16_t lightLux;
  uint8_t lightHours;
  uint8_t waterBelow;
  uint8_t preset;
  uint8_t overrides;
};

// Starting points for the dashboard. Each field can be overridden independently.
constexpr PlantTargets PLANT_PRESETS[] = {
  {18, 26, 2500, 6, 35, 0, 0},  // Indoor foliage
  {18, 27, 2500, 6, 35, 1, 0},  // Pothos
  {16, 28,  500, 6, 20, 2, 0},  // Snake plant
  {18, 24, 2500, 6, 50, 3, 0},  // Fern
};
constexpr size_t PRESET_COUNT = sizeof(PLANT_PRESETS) / sizeof(PLANT_PRESETS[0]);
PlantTargets targets = PLANT_PRESETS[0];
enum class WateringHint { Normal, WaterSoon, RecentRise, WetTooLong };
WateringHint wateringHint();
float lightLux = NAN;
uint32_t lastSensorSampleAt = 0;
uint32_t sceneStartedAt = 0;
uint32_t lastFrameAt = 0;
uint32_t currentFrequency = 0;
DayReadings daily[STORED_DAYS]{};
UndatedReadings undated{};
RTC_DATA_ATTR time_t loggingOrigin = -1;
RTC_DATA_ATTR uint32_t lastLoggedHour = UINT32_MAX;
RTC_DATA_ATTR uint16_t offlineSession = 0;
bool storageReady = false;
bool servoReady = false;
bool powerTestMode = true;
bool demoMode = false;
uint16_t appliedServoUs = 0;
uint16_t targetServoUs = 0;
uint32_t lastDialStepAt = 0;
uint16_t pointerUs[DIAL_SLOTS]{};
uint16_t projectServoUs[DIAL_TEST_STEPS]{};
bool holdManualPointer = false;
uint16_t manualServoUs = 0;
ServoCalibration pendingServoCal{0, SERVO_CENTER_US, 0};
ProjectTest projectTest = ProjectTest::Idle;
uint32_t projectStageAt = 0;
uint32_t projectSampleAt = 0;
bool projectTouchSeen = false;

bool calibrated() {
  return dryReference && moistReference &&
         abs(int(moistReference) - int(dryReference)) >= MIN_CALIBRATION_SPAN;
}

int moistureScore(uint16_t raw) {
  return (int(raw) - int(dryReference)) * 100 / (int(moistReference) - int(dryReference));
}

uint32_t localDay(time_t stamp) {
  if (stamp < 1735689600) return 0;  // Clock is unset before January 2025.
  struct tm noon{};
  localtime_r(&stamp, &noon);
  noon.tm_hour = 12;
  noon.tm_min = 0;
  noon.tm_sec = 0;
  noon.tm_isdst = -1;
  return mktime(&noon) / SECONDS_PER_DAY;
}

void dateLabel(uint32_t day, char *label, size_t size) {
  const time_t noon = time_t(day) * SECONDS_PER_DAY + 12 * 3600;
  struct tm date{};
  localtime_r(&noon, &date);
  strftime(label, size, "%Y-%m-%d", &date);
}

void loadHistory() {
  storageReady = storage.begin("plantweek", false);
  if (!storageReady) {
    Serial.println("Storage unavailable. History stays in RAM.");
    return;
  }
  if (storage.isKey("cal")) {
    const uint32_t refs = storage.getUInt("cal", 0);
    dryReference = refs >> 16;
    moistReference = refs & 0xFFFF;
    if (!calibrated()) {
      dryReference = DEFAULT_DRY_REFERENCE;
      moistReference = DEFAULT_MOIST_REFERENCE;
    }
  }
  for (int i = 0; i < STORED_DAYS; ++i) {
    char key[4];
    snprintf(key, sizeof(key), "m%d", i);
    auto &record = daily[i];
    if (storage.getBytesLength(key) == sizeof(record)) {
      if (storage.getBytes(key, &record, sizeof(record)) == sizeof(record) &&
          record.count <= MAX_DAILY_SAMPLES) continue;
      record = {};
    }
    snprintf(key, sizeof(key), "d%d", i);
    LegacyDayReadings legacy{};
    if (storage.getBytesLength(key) == sizeof(legacy) &&
        storage.getBytes(key, &legacy, sizeof(legacy)) == sizeof(legacy) &&
        legacy.count <= MAX_DAILY_SAMPLES) {
      record.day = legacy.day;
      record.lastBucket = legacy.lastBucket;
      record.count = legacy.count;
      for (uint16_t j = 0; j < legacy.count; ++j) {
        record.samples[j] = {0, NAN, INT16_MIN, legacy.samples[j]};
      }
    }
  }
  if (storage.getBytesLength("undated") == sizeof(undated)) {
    if (storage.getBytes("undated", &undated, sizeof(undated)) != sizeof(undated) ||
        undated.count > MAX_UNDATED_SAMPLES || undated.next >= MAX_UNDATED_SAMPLES) {
      undated = {};
    }
  }
}

SensorSample currentSample(uint32_t stamp) {
  const float scaled = probeTemperature * 10.0f;
  const int16_t probe = isfinite(scaled) && scaled > INT16_MIN && scaled < INT16_MAX
      ? int16_t(lroundf(scaled)) : INT16_MIN;
  return {stamp, isfinite(lightLux) && lightLux >= 0 ? lightLux : NAN,
          probe, soilValid ? soilRaw : uint16_t(0)};
}

uint32_t loggingUptime(time_t now) {
  return now > loggingOrigin ? uint32_t(now - loggingOrigin) : 0;
}

bool setLoggingClock(time_t stamp) {
  const uint32_t elapsed = loggingUptime(time(nullptr));
  const timeval tv = {stamp, 0};
  if (settimeofday(&tv, nullptr) != 0) return false;
  loggingOrigin = stamp - elapsed;
  return true;
}

void archiveReadings() {
  if (demoMode || (!soilValid && (!isfinite(lightLux) || lightLux < 0))) return;
  const time_t now = time(nullptr);
  const uint32_t uptime = loggingUptime(now);
  const uint32_t hour = uptime / LOG_INTERVAL_SECONDS;
  if (lastLoggedHour == hour) return;
  lastLoggedHour = hour;
  const uint32_t day = localDay(now);
  if (!day) {
    if (!offlineSession) {
      offlineSession = storageReady ? uint16_t(storage.getUShort("run", 0) % 4095 + 1) : 1;
      if (storageReady && storage.putUShort("run", offlineSession) != sizeof(offlineSession)) {
        Serial.println("Could not save offline session number");
      }
    }
    const uint32_t stamp = (uint32_t(offlineSession) << 20) | (uptime & OFFLINE_TIME_MASK);
    undated.samples[undated.next] = currentSample(stamp);
    undated.next = (undated.next + 1) % MAX_UNDATED_SAMPLES;
    if (undated.count < MAX_UNDATED_SAMPLES) ++undated.count;
    ++historyRevision;
    archiveWriteOk = storageReady && storage.putBytes("undated", &undated, sizeof(undated)) == sizeof(undated);
    if (storageReady && !archiveWriteOk) {
      Serial.println("Could not save offline sample to flash");
    }
    return;
  }
  const int slot = day % STORED_DAYS;
  DayReadings &record = daily[slot];
  const uint32_t bucket = now / LOG_INTERVAL_SECONDS;
  if (record.day > day) return;
  if (record.day == day && record.count &&
      record.samples[record.count - 1].stamp / LOG_INTERVAL_SECONDS >= bucket) return;
  if (record.day != day) record = {day, 0, 0, {}};
  if (record.count == MAX_DAILY_SAMPLES) return;
  record.samples[record.count++] = currentSample(uint32_t(now));
  ++historyRevision;
  record.lastBucket = bucket;
  if (storageReady) {
    char key[4];
    snprintf(key, sizeof(key), "m%d", slot);
    archiveWriteOk = storage.putBytes(key, &record, sizeof(record)) == sizeof(record);
    if (!archiveWriteOk) {
      Serial.println("Could not save history to flash");
    }
  }
}

uint16_t dailyMedian(uint32_t day) {
  if (!day) return 0;
  const DayReadings &record = daily[day % STORED_DAYS];
  if (record.day != day || !record.count) return 0;
  uint16_t sorted[MAX_DAILY_SAMPLES];
  int valid = 0;
  for (uint16_t i = 0; i < record.count; ++i) {
    if (record.samples[i].soil) sorted[valid++] = record.samples[i].soil;
  }
  if (!valid) return 0;
  std::sort(sorted, sorted + valid);
  const int upper = valid / 2;
  return (uint32_t(sorted[upper]) + sorted[(valid - 1) / 2]) / 2;
}

constexpr uint16_t DEMO_RAW[WEEK_DAYS] = {680, 650, 480, 320, 390, 470, 650};

bool writeServoPulse(uint16_t pulseUs) {
  // 50 Hz, 14-bit PWM.
  const uint32_t duty = (uint32_t(pulseUs) * 16384 + 10000) / 20000;
  if (!servoReady || !ledcWrite(SERVO_PIN, duty)) return false;
  appliedServoUs = pulseUs;
  return true;
}

bool validServoCalibration(const ServoCalibration &cal) {
  const int leftHalf = int(cal.middle) - int(cal.left);
  const int rightHalf = int(cal.right) - int(cal.middle);
  return cal.left >= SERVO_CAL_MIN_US && cal.left <= SERVO_CAL_MAX_US &&
         cal.right >= SERVO_CAL_MIN_US && cal.right <= SERVO_CAL_MAX_US &&
         ((leftHalf >= 3 && rightHalf >= 3) || (leftHalf <= -3 && rightHalf <= -3));
}

void applyServoCalibration(const ServoCalibration &cal) {
  constexpr int middle = DIAL_CENTER_SLOT;
  for (int i = 0; i <= middle; ++i) {
    pointerUs[i] = (cal.left * (middle - i) + cal.middle * i + middle / 2) / middle;
    pointerUs[middle + i] = (cal.middle * (middle - i) + cal.right * i + middle / 2) / middle;
  }
  projectServoUs[0] = cal.middle;
  for (size_t i = 0; i < DIAL_TEST_STEPS - 2; ++i) {
    projectServoUs[i + 1] = pointerUs[DIAL_TEST_SLOTS[i]];
  }
  projectServoUs[DIAL_TEST_STEPS - 1] = cal.middle;
  targetServoUs = 0;
}

void loadServoCalibration() {
  ServoCalibration stored{};
  if (storageReady && storage.getBytesLength(SERVO_CAL_KEY) == sizeof(stored) &&
      storage.getBytes(SERVO_CAL_KEY, &stored, sizeof(stored)) == sizeof(stored) &&
      validServoCalibration(stored)) {
    pendingServoCal = stored;
    applyServoCalibration(stored);
    Serial.printf("Servo calibration | %u / %u / %u us\n",
                  unsigned(stored.left), unsigned(stored.middle), unsigned(stored.right));
  } else {
    pendingServoCal = {1300, SERVO_CENTER_US, 1700};
    applyServoCalibration(pendingServoCal);
  }
}

int plantHealthScore() {
  if (demoMode) return DEMO_DIAL_SCORE;
  if (!soilValid || !calibrated()) return -1;
  const int moisture = moistureScore(soilRaw);
  int health = moisture < int(targets.waterBelow) - 15 ? 20 : moisture < targets.waterBelow ? 55 : 85;
  if (wateringHint() == WateringHint::WetTooLong) health = min(health, 55);
  if (!isfinite(probeTemperature)) return -1;
  const float deviation = max(targets.minTemp - probeTemperature, probeTemperature - targets.maxTemp);
  const int temperatureHealth = deviation > TEMP_WARNING_MARGIN_C ? 20 : deviation > 0 ? 55 : 85;
  return min(health, temperatureHealth);
}

const char *healthLabel(int score) {
  if (score < 0) return "No reading";
  if (score < HEALTH_BAD_BELOW) return "BAD";
  if (score < HEALTH_GOOD_AT) return "NEED MORE CARE";
  return "GOOD";
}

uint16_t dialPulseForScore(int score) {
  const int slot = score < HEALTH_BAD_BELOW ? DIAL_BAD : score < HEALTH_GOOD_AT ? DIAL_WATCH : DIAL_GOOD;
  return pointerUs[slot];
}

void refreshSoilDial() {
  if (powerTestMode || holdManualPointer) return;
  const int score = plantHealthScore();
  // The printed scale has no missing-data position. Hold the last physical position.
  targetServoUs = score < 0 ? 0 : dialPulseForScore(score);
}

void pollSoilDial(uint32_t now) {
  if (!servoReady || !targetServoUs || appliedServoUs == targetServoUs ||
      now - lastDialStepAt < DIAL_STEP_MS) return;
  lastDialStepAt = now;
  const int delta = int(targetServoUs) - int(appliedServoUs);
  if (!appliedServoUs) {
    writeServoPulse(targetServoUs);
    return;
  }
  writeServoPulse(uint16_t(int(appliedServoUs) +
      constrain(delta, -int(DIAL_SLEW_STEP_US), int(DIAL_SLEW_STEP_US))));
}


bool responds(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

uint8_t initOled() {
  oledReady = false;
  const uint8_t addresses[] = {0x3C, 0x3D};
  for (const uint8_t address : addresses) {
    if (!responds(address)) continue;
    if (!oled.begin(SSD1306_SWITCHCAPVCC, address, false, false)) continue;
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextWrap(false);
    oledReady = true;
    return address;
  }
  return 0;
}

void initSensors(bool singleLightReading = false) {
  soilReady = responds(SOIL_ADDRESS) && soil.begin(SOIL_ADDRESS);
  lightAddress = 0;
  for (const uint8_t address : LIGHT_ADDRESSES) {
    if (!responds(address)) continue;
    const auto mode = singleLightReading ? BH1750::ONE_TIME_HIGH_RES_MODE : BH1750::CONTINUOUS_HIGH_RES_MODE;
    if (!light.begin(mode, address, &Wire)) continue;
    lightAddress = address;
    break;
  }
}

void scanI2c() {
  Serial.printf("I2C SCAN | SDA GPIO%d | SCL GPIO%d\n", SDA_PIN, SCL_PIN);
  uint8_t found = 0;
  for (uint8_t address = 0x08; address <= 0x77; ++address) {
    if (!responds(address)) continue;
    Serial.printf("I2C | found 0x%02X\n", unsigned(address));
    ++found;
  }
  Serial.printf("I2C SCAN done | %u device(s)\n", unsigned(found));
}

SoilState soilState() {
  if (!soilValid) return SoilState::NoReading;
  if (!calibrated()) return SoilState::Calibrate;
  return moistureScore(soilRaw) < targets.waterBelow ? SoilState::Dry : SoilState::MoistEnough;
}

const char *soilStatus() {
  switch (soilState()) {
    case SoilState::NoReading: return "NO SOIL READING";
    case SoilState::Calibrate: return "CALIBRATE SOIL";
    case SoilState::Dry: return "SOIL DRY";
    case SoilState::MoistEnough: return "SOIL MOIST ENOUGH";
  }
  return "--";
}

void sampleSensors() {
  soilRaw = soilReady && responds(SOIL_ADDRESS) ? soil.touchRead(0) : 0;
  soilValid = soilRaw != 0 && soilRaw != UINT16_MAX;
  probeTemperature = soilValid ? soil.getTemp() : NAN;
  lightLux = lightAddress && responds(lightAddress) ? light.readLightLevel() : NAN;
}

void printReadings() {
  Serial.print("soil_raw=");
  if (soilValid) Serial.print(soilRaw);
  else Serial.print("NA");
  Serial.print(" | probe_c=");
  if (isfinite(probeTemperature)) Serial.print(probeTemperature, 1);
  else Serial.print("NA");
  Serial.print(" | light_lux=");
  if (isfinite(lightLux) && lightLux >= 0) Serial.print(lightLux, 1);
  else Serial.print("NA");
  Serial.printf(" | state=%s | dry_ref=%u | moist_ref=%u\n", soilStatus(),
                unsigned(dryReference), unsigned(moistReference));
}

void captureSoilReference(bool dry) {
  sampleSensors();
  if (!soilValid) {
    Serial.println("Cannot calibrate. Check the I2C soil sensor at 0x36.");
    return;
  }
  if (dry) dryReference = soilRaw;
  else moistReference = soilRaw;
  Serial.printf("Captured %s reference: %u\n", dry ? "dry" : "moist", unsigned(soilRaw));
  if (calibrated() && storageReady) {
    const uint32_t refs = (uint32_t(dryReference) << 16) | moistReference;
    if (storage.putUInt("cal", refs) != sizeof(refs)) Serial.println("Could not save calibration");
  } else if (dryReference && moistReference && !calibrated()) {
    Serial.println("Readings are too close. Retest with clearly dry and moist soil.");
  }
  printReadings();
}

bool setLocalClock(const char *text) {
  int year, month, day, hour, minute, consumed = 0;
  if (sscanf(text, "%d-%d-%d %d:%d%n", &year, &month, &day, &hour, &minute, &consumed) != 5 ||
      text[consumed] || year < 2025 || year > 2099 || month < 1 || month > 12 ||
      day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59) return false;
  struct tm date{};
  date.tm_year = year - 1900;
  date.tm_mon = month - 1;
  date.tm_mday = day;
  date.tm_hour = hour;
  date.tm_min = minute;
  date.tm_isdst = -1;
  const time_t stamp = mktime(&date);
  if (date.tm_year != year - 1900 || date.tm_mon != month - 1 || date.tm_mday != day ||
      date.tm_hour != hour || date.tm_min != minute) return false;
  return setLoggingClock(stamp);
}

void printWeek() {
  const uint32_t today = localDay(time(nullptr));
  if (!today) {
    Serial.println("No date set. Use TIME YYYY-MM-DD HH:MM or open the PlantWeek webpage.");
    return;
  }
  Serial.println("date,soil_raw_median,samples");
  for (int i = 0; i < WEEK_DAYS; ++i) {
    const uint32_t day = today - WEEK_DAYS + i;
    char label[12];
    dateLabel(day, label, sizeof(label));
    const uint16_t raw = dailyMedian(day);
    if (!raw) {
      Serial.printf("%s,,0\n", label);
      continue;
    }
    const DayReadings &record = daily[day % STORED_DAYS];
    unsigned valid = 0;
    for (uint16_t j = 0; j < record.count; ++j) {
      if (record.samples[j].soil) ++valid;
    }
    Serial.printf("%s,%u,%u\n", label, unsigned(raw), valid);
  }
}

constexpr char HISTORY_HEADER[] = "time,offline_session,uptime_s,soil_raw,probe_c,light_lux\n";

void formatSampleCsv(const SensorSample &sample, uint32_t day, char *buffer, size_t size) {
  char label[32] = "";
  char session[8] = "";
  char uptime[12] = "";
  if (day) {
    if (sample.stamp) {
      const time_t stamp = sample.stamp;
      struct tm local{};
      localtime_r(&stamp, &local);
      strftime(label, sizeof(label), "%Y-%m-%dT%H:%M:%S%z", &local);
    } else {
      dateLabel(day, label, sizeof(label));
    }
  } else {
    snprintf(session, sizeof(session), "%lu", static_cast<unsigned long>(sample.stamp >> 20));
    snprintf(uptime, sizeof(uptime), "%lu", static_cast<unsigned long>(sample.stamp & OFFLINE_TIME_MASK));
  }
  char soilValue[8] = "";
  char probeValue[16] = "";
  char lightValue[48] = "";
  if (sample.soil) snprintf(soilValue, sizeof(soilValue), "%u", unsigned(sample.soil));
  if (sample.probeTenths != INT16_MIN) snprintf(probeValue, sizeof(probeValue), "%.1f", sample.probeTenths / 10.0);
  if (isfinite(sample.lux)) snprintf(lightValue, sizeof(lightValue), "%.1f", double(sample.lux));
  snprintf(buffer, size, "%s,%s,%s,%s,%s,%s\n", label, session, uptime, soilValue, probeValue, lightValue);
}

template<typename WriteRow>
void writeHistoryCsv(WriteRow writeRow) {
  writeRow(HISTORY_HEADER);
  char row[128];
  uint32_t lastDay = 0;
  for (const auto &record : daily) {
    if (record.count && record.day > lastDay) lastDay = record.day;
  }
  if (lastDay) {
    for (uint32_t day = lastDay - (STORED_DAYS - 1); day <= lastDay; ++day) {
      const auto &record = daily[day % STORED_DAYS];
      if (record.day != day) continue;
      for (uint16_t i = 0; i < record.count; ++i) {
        formatSampleCsv(record.samples[i], day, row, sizeof(row));
        writeRow(row);
      }
    }
  }
  const uint16_t first = (undated.next + MAX_UNDATED_SAMPLES - undated.count) % MAX_UNDATED_SAMPLES;
  for (uint16_t i = 0; i < undated.count; ++i) {
    formatSampleCsv(undated.samples[(first + i) % MAX_UNDATED_SAMPLES], 0, row, sizeof(row));
    writeRow(row);
  }
}

void printData() {
  writeHistoryCsv([](const char *row) { Serial.print(row); });
  Serial.println("DATA END");
}

void sendHistoryCsv() {
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.sendHeader("Content-Disposition", "attachment; filename=plantweek-history.csv");
  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "text/csv; charset=utf-8", "");
  char chunk[1024];
  size_t used = 0;
  writeHistoryCsv([&](const char *row) {
    const size_t length = strlen(row);
    if (used + length > sizeof(chunk)) {
      webServer.sendContent(chunk, used);
      used = 0;
    }
    memcpy(chunk + used, row, length);
    used += length;
  });
  if (used) webServer.sendContent(chunk, used);
}

bool validTemperatureRange(float low, float high) {
  return isfinite(low) && isfinite(high) && low >= 0 && high <= 50 && low < high;
}

bool validTargets(const PlantTargets &value) {
  return value.preset < PRESET_COUNT && value.overrides < 32 &&
         validTemperatureRange(value.minTemp, value.maxTemp) &&
         value.lightLux >= 1 && value.lightLux <= 60000 &&
         value.lightHours >= 1 && value.lightHours <= 24 && value.waterBelow <= 80;
}

void loadPlantTargets() {
  if (!storageReady) return;
  PlantTargets saved{};
  if (storage.getBytesLength("plant-targets") == sizeof(saved) &&
      storage.getBytes("plant-targets", &saved, sizeof(saved)) == sizeof(saved) &&
      validTargets(saved)) {
    targets = saved;
    return;
  }
  float legacy[2]{};
  if (storage.getBytesLength("temp-range") == sizeof(legacy) &&
      storage.getBytes("temp-range", legacy, sizeof(legacy)) == sizeof(legacy) &&
      validTemperatureRange(legacy[0], legacy[1])) {
    targets.minTemp = legacy[0];
    targets.maxTemp = legacy[1];
    targets.overrides = 3;
  }
}

bool readTarget(const char *key, float minValue, float maxValue, bool integer,
                float &value, uint8_t bit, uint8_t &overrides) {
  const String input = webServer.arg(key);
  if (!input.length()) return true;
  char *end = nullptr;
  const float parsed = strtof(input.c_str(), &end);
  if (end == input.c_str() || *end || !isfinite(parsed) ||
      parsed < minValue || parsed > maxValue || (integer && truncf(parsed) != parsed)) return false;
  value = parsed;
  overrides |= bit;
  return true;
}

void setPlantTargets() {
  if (!storageReady) {
    webServer.send(503, "text/plain", "Settings storage unavailable");
    return;
  }
  float preset = 0;
  uint8_t ignored = 0;
  if (!webServer.hasArg("preset") ||
      !readTarget("preset", 0, PRESET_COUNT - 1, true, preset, 0, ignored)) {
    webServer.send(400, "text/plain", "Choose a plant preset.");
    return;
  }
  PlantTargets updated = PLANT_PRESETS[uint8_t(preset)];
  float water = updated.waterBelow;
  float lux = updated.lightLux;
  float hours = updated.lightHours;
  if (!readTarget("min", 0, 50, false, updated.minTemp, 1, updated.overrides) ||
      !readTarget("max", 0, 50, false, updated.maxTemp, 2, updated.overrides) ||
      !readTarget("water", 0, 80, true, water, 4, updated.overrides) ||
      !readTarget("lux", 1, 60000, true, lux, 8, updated.overrides) ||
      !readTarget("hours", 1, 24, true, hours, 16, updated.overrides) ||
      !validTemperatureRange(updated.minTemp, updated.maxTemp)) {
    webServer.send(400, "text/plain", "Check the ranges. Minimum temperature must be below maximum.");
    return;
  }
  updated.waterBelow = uint8_t(water);
  updated.lightLux = uint16_t(lux);
  updated.lightHours = uint8_t(hours);
  if (storage.putBytes("plant-targets", &updated, sizeof(updated)) != sizeof(updated)) {
    webServer.send(500, "text/plain", "Could not save targets");
    return;
  }
  targets = updated;
  refreshSoilDial();
  webServer.send(204);
}

const char *lightLabel(float lux) {
  if (!isfinite(lux) || lux < 0) return "--";
  if (lux < 2500) return "Dim";
  if (lux < 10000) return "Moderate";
  return "Bright";
}

const char *soilLabel() {
  if (!soilValid || !calibrated()) return "--";
  const int score = moistureScore(soilRaw);
  if (score < targets.waterBelow) return "Dry";
  return score >= WET_SOIL_LEVEL ? "Wet" : "Moist";
}

WateringHint wateringHint() {
  if (!soilValid || !calibrated()) return WateringHint::Normal;
  const int score = constrain(moistureScore(soilRaw), 0, 100);
  if (score < targets.waterBelow) return WateringHint::WaterSoon;
  const uint32_t now = time(nullptr);
  const uint32_t today = localDay(now);
  if (!today) return WateringHint::Normal;
  bool wetRun = score >= WET_SOIL_LEVEL;
  uint32_t newerAt = now;
  int newerScore = score;
  for (uint32_t offset = 0; offset <= 2; ++offset) {
    const uint32_t day = today - offset;
    const auto &record = daily[day % STORED_DAYS];
    if (record.day != day) continue;
    for (int i = record.count - 1; i >= 0; --i) {
      const SensorSample &sample = record.samples[i];
      if (!sample.stamp || sample.stamp >= newerAt) continue;
      if (!sample.soil || newerAt - sample.stamp > MAX_SAMPLE_GAP_SECONDS) return WateringHint::Normal;
      const int olderScore = constrain(moistureScore(sample.soil), 0, 100);
      wetRun = wetRun && olderScore >= WET_SOIL_LEVEL;
      if (wetRun && now - sample.stamp >= WET_WARNING_SECONDS) return WateringHint::WetTooLong;
      if (now - newerAt <= RECENT_WATERING_SECONDS &&
          newerScore >= targets.waterBelow && newerScore - olderScore >= WATERING_RISE) {
        return WateringHint::RecentRise;
      }
      if (!wetRun && now - sample.stamp > RECENT_WATERING_SECONDS) return WateringHint::Normal;
      newerAt = sample.stamp;
      newerScore = olderScore;
    }
  }
  return WateringHint::Normal;
}

const char *wateringMessage(WateringHint hint) {
  switch (hint) {
    case WateringHint::WaterSoon: return "Soil is dry. Check if it needs watering.";
    case WateringHint::RecentRise: return "Likely watered recently.";
    case WateringHint::WetTooLong: return "Soil has stayed wet. Check drainage.";
    default: return "";
  }
}

int estimatedLightHours(uint32_t day) {
  if (!day) return -1;
  const auto &record = daily[day % STORED_DAYS];
  if (record.day != day) return -1;
  int qualifying = 0;
  bool hasLight = false;
  uint32_t lastBrightBucket = UINT32_MAX;
  for (uint16_t i = 0; i < record.count; ++i) {
    const auto &sample = record.samples[i];
    const float lux = sample.lux;
    if (!sample.stamp || !isfinite(lux) || lux < 0) continue;
    hasLight = true;
    const uint32_t bucket = sample.stamp / LOG_INTERVAL_SECONDS;
    if (lux >= targets.lightLux && bucket != lastBrightBucket) {
      ++qualifying;
      lastBrightBucket = bucket;
    }
  }
  return hasLight ? qualifying : -1;
}

void sendLiveReadings() {
  const SensorSample sample = currentSample(0);
  char soilValue[8] = "null";
  char probeValue[16] = "null";
  char lightValue[48] = "null";
  if (sample.soil) snprintf(soilValue, sizeof(soilValue), "%u", unsigned(sample.soil));
  if (sample.probeTenths != INT16_MIN) snprintf(probeValue, sizeof(probeValue), "%.1f", sample.probeTenths / 10.0);
  if (isfinite(sample.lux)) snprintf(lightValue, sizeof(lightValue), "%.1f", double(sample.lux));
  char moistureValue[8] = "null";
  if (sample.soil && calibrated()) {
    snprintf(moistureValue, sizeof(moistureValue), "%d", constrain(moistureScore(sample.soil), 0, 100));
  }
  const uint32_t day = localDay(time(nullptr));
  const int lightHours = estimatedLightHours(day);
  const WateringHint hint = wateringHint();
  char hoursValue[8] = "null";
  if (lightHours >= 0) snprintf(hoursValue, sizeof(hoursValue), "%d", lightHours);
  char json[1024];
  snprintf(json, sizeof(json),
           R"({"soil":%s,"moisture":%s,"probe":%s,"lux":%s,"soilLabel":"%s","lightLabel":"%s","health":"%s","watering":"%s","dryRef":%u,"wetRef":%u,"lightHours":%s,"targetMin":%.1f,"targetMax":%.1f,"waterBelow":%u,"targetLux":%u,"targetHours":%u,"preset":%u,"overrides":%u,"clockSet":%s,"storageOk":%s,"revision":%lu})",
           soilValue, moistureValue, probeValue, lightValue, soilLabel(), lightLabel(lightLux),
           healthLabel(plantHealthScore()), wateringMessage(hint),
           unsigned(dryReference), unsigned(moistReference), hoursValue,
           double(targets.minTemp), double(targets.maxTemp), unsigned(targets.waterBelow),
           unsigned(targets.lightLux), unsigned(targets.lightHours), unsigned(targets.preset),
           unsigned(targets.overrides), day ? "true" : "false",
           storageReady && archiveWriteOk ? "true" : "false",
           static_cast<unsigned long>(historyRevision));
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(200, "application/json", json);
}

void setWebClock() {
  if (localDay(time(nullptr))) {
    webServer.send(204);
    return;
  }
  const String value = webServer.arg("epoch");
  if (value.length() != 10 || strspn(value.c_str(), "0123456789") != value.length()) {
    webServer.send(400, "text/plain", "Invalid clock value");
    return;
  }
  const unsigned long stamp = strtoul(value.c_str(), nullptr, 10);
  if (stamp < 1735689600UL || stamp > 4102444799UL) {
    webServer.send(400, "text/plain", "Clock must be between 2025 and 2099");
    return;
  }
  if (!setLoggingClock(time_t(stamp))) {
    webServer.send(500, "text/plain", "Could not set device clock");
    return;
  }
  Serial.println("Clock set from browser");
  webServer.send(204);
}

bool usbHostActive(uint32_t now) {
  // Brief USB bus pauses should not make the board disappear during an upload.
  static bool seenHost = false;
  static uint32_t lastSeenAt = 0;
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE == 1
  const bool connected = HWCDC::isPlugged();
#elif ARDUINO_USB_CDC_ON_BOOT
  const bool connected = static_cast<bool>(USB);
#else
  const bool connected = false;
#endif
  if (connected) {
    seenHost = true;
    lastSeenAt = now;
    return true;
  }
  if (seenHost && now - lastSeenAt >= 2000) seenHost = false;
  return seenHost;
}

const char *requestSleep() {
  if (sleepRequested) return nullptr;
  if (usbHostActive(millis())) return "USB connected. Unplug USB to test deep sleep.";
  if (powerTestMode || demoMode) return "Return to live mode before sleeping.";
  if (!oledReady || (!responds(0x3C) && !responds(0x3D))) {
    return "OLED unavailable. Device is still awake.";
  }
  const uint32_t touch = touchRead(TOUCH_PIN);
  if (!touch) return "Foil touch input unavailable. Device is still awake.";
  if (touch >= TOUCH_RELEASE_THRESHOLD) return "Release the foil before sleeping.";
  sleepRequested = true;
  return nullptr;
}

void startPlantWeb() {
  if (!WiFi.mode(WIFI_AP) || !WiFi.softAP(WEB_WIFI_NAME, WEB_WIFI_PASSWORD)) {
    Serial.println("WEB | could not start PlantWeek Wi-Fi");
    return;
  }
  webServer.on("/", HTTP_GET, []() { webServer.send_P(200, "text/html; charset=utf-8", PLANT_WEB_PAGE); });
  webServer.on("/api/live", HTTP_GET, sendLiveReadings);
  webServer.on("/api/clock", HTTP_POST, setWebClock);
  webServer.on("/api/preferences", HTTP_POST, setPlantTargets);
  webServer.on("/history.csv", HTTP_GET, sendHistoryCsv);
  webServer.begin();
  webReady = true;
  Serial.print("WEB | join PlantWeek | http://");
  Serial.println(WiFi.softAPIP());
}

template <size_t N>
uint32_t cueFrequency(const SoundCue (&cues)[N], uint32_t age) {
  for (const SoundCue &cue : cues) {
    if (age < cue.startMs) return 0;
    const uint32_t elapsed = age - cue.startMs;
    if (elapsed < cue.durationMs) {
      const int32_t delta = int32_t(cue.toHz) - int32_t(cue.fromHz);
      const int32_t step = int32_t(elapsed / SLIDE_STEP_MS * SLIDE_STEP_MS);
      return cue.fromHz + delta * step / cue.durationMs;
    }
  }
  return 0;
}

uint32_t soundFrequency(Mood currentMood, uint32_t age) {
  switch (currentMood) {
    case Mood::Happy: return cueFrequency(HAPPY_SOUND, age);
    case Mood::Thirsty: return cueFrequency(THIRSTY_SOUND, age);
    case Mood::Neutral: return cueFrequency(NEUTRAL_SOUND, age);
  }
  return 0;
}

void setBuzzer(uint32_t frequency) {
  if (!buzzerReady || frequency == currentFrequency) return;
  ledcWriteTone(BUZZER_PIN, frequency);
  currentFrequency = frequency;
}

void drawClosedEyes() {
  oled.fillRoundRect(21, 25, 30, 5, 2, SSD1306_WHITE);
  oled.fillRoundRect(77, 25, 30, 5, 2, SSD1306_WHITE);
}

void drawSleep() {
  constexpr uint8_t sleepContrast = 0x18;
  oled.ssd1306_command(SSD1306_SETCONTRAST);
  oled.ssd1306_command(sleepContrast);
  oled.drawRoundRect(28, 18, 58, 34, 11, SSD1306_WHITE);
  for (const int x : {37, 62}) {
    oled.drawLine(x, 32, x + 4, 36, SSD1306_WHITE);
    oled.drawFastHLine(x + 4, 36, 5, SSD1306_WHITE);
    oled.drawLine(x + 8, 36, x + 12, 32, SSD1306_WHITE);
  }
  oled.drawCircle(57, 43, 2, SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(90, 15);
  oled.print('Z');
  oled.setTextSize(2);
  oled.setCursor(99, 3);
  oled.print('Z');
}

void drawFace(Mood mood, uint32_t age) {
  constexpr uint16_t ink = SSD1306_WHITE;

  switch (mood) {
    case Mood::Happy: {
      const uint32_t blinkPhase = age % 1500;
      int leftEyeHeight = 23;
      if (blinkPhase >= 450 && blinkPhase < 750) {
        leftEyeHeight = (blinkPhase >= 525 && blinkPhase < 675) ? 3 : 11;
      }
      oled.fillRoundRect(28, 25 - leftEyeHeight / 2, 16, leftEyeHeight,
                         min(7, leftEyeHeight / 2), ink);
      oled.fillRoundRect(84, 14, 16, 23, 7, ink);
      oled.fillCircle(64, 40, 12, ink);
      oled.fillCircle(64, 34, 13, SSD1306_BLACK);
      break;
    }
    case Mood::Thirsty: {
      oled.fillRoundRect(23, 18, 25, 17, 6, ink);
      oled.fillRoundRect(80, 18, 25, 17, 6, ink);
      oled.fillTriangle(20, 17, 49, 8, 49, 13, ink);
      oled.fillTriangle(79, 8, 108, 17, 79, 13, ink);

      // The tears travel down the cheeks in opposite phases.
      const int leftY = 41 + (age % 750) / 75;
      const int rightY = 41 + ((age + 375) % 750) / 75;
      oled.fillTriangle(30, leftY - 5, 26, leftY + 2, 34, leftY + 2, ink);
      oled.fillCircle(30, leftY + 2, 4, ink);
      oled.fillTriangle(98, rightY - 5, 94, rightY + 2, 102, rightY + 2, ink);
      oled.fillCircle(98, rightY + 2, 4, ink);

      oled.fillRoundRect(46, 44, 36, 17, 8, ink);
      oled.fillRoundRect(43, 49, 42, 14, 7, SSD1306_BLACK);
      break;
    }
    case Mood::Neutral:
      oled.fillRoundRect(23, 16, 26, 20, 7, ink);
      oled.fillRoundRect(79, 16, 26, 20, 7, ink);
      oled.fillRoundRect(50, 46, 28, 5, 2, ink);
      break;
  }
}


void drawValues() {
  oled.setTextSize(1);
  oled.setCursor(4, 10);
  oled.print("Soil: ");
  oled.print(soilLabel());

  oled.setCursor(4, 28);
  oled.print("Temp: ");
  if (isfinite(probeTemperature)) {
    oled.print(probeTemperature, 1);
    oled.print(" C");
  } else oled.print("--");

  oled.setCursor(4, 46);
  oled.print("Light: ");
  oled.print(lightLabel(lightLux));
}


void showPage(Page page, uint32_t age) {
  const bool leavingSleep = displayedPage == Page::Sleep && page != Page::Sleep;
  displayedPage = page;
  if (!oledReady) return;

  if (leavingSleep) {
    oled.ssd1306_command(SSD1306_SETCONTRAST);
    oled.ssd1306_command(0x8F);
  }
  oled.clearDisplay();
  switch (page) {
    case Page::Sleep: drawSleep(); break;
    case Page::Face: drawFace(mood, age); break;
    case Page::Values: drawValues(); break;
  }
  oled.display();
}

void startScene(Mood nextMood, const char *name) {
  setBuzzer(0);
  mood = nextMood;
  awake = true;
  showPage(Page::Face, 0);
  sceneStartedAt = millis();
  lastFrameAt = sceneStartedAt;
  setBuzzer(soundFrequency(mood, 0));
  Serial.printf("Scene: %s\n", name);
}

void startTouchScene() {
  const SoilState state = soilState();
  const Mood nextMood = demoMode ? Mood::Neutral :
                        state == SoilState::Dry ? Mood::Thirsty :
                        state == SoilState::MoistEnough ? Mood::Happy : Mood::Neutral;
  holdManualPointer = false;
  if (!servoReady) servoReady = ledcAttach(SERVO_PIN, 50, 14);
  refreshSoilDial();
  startScene(nextMood, "TOUCH");
}

constexpr uint32_t STRIP_TEST_COLORS[] = {0xFF0000, 0x00FF00, 0x0000FF};
constexpr size_t STRIP_COLOR_STEPS = sizeof(STRIP_TEST_COLORS) / sizeof(STRIP_TEST_COLORS[0]);
constexpr size_t STRIP_TEST_STEPS = STRIP_COLOR_STEPS + STORED_DAYS;
constexpr size_t SERVO_TEST_STEPS = sizeof(SERVO_TEST_US) / sizeof(SERVO_TEST_US[0]);
size_t stripTestStep = STRIP_TEST_STEPS;
uint32_t stripTestChangedAt = 0;
size_t servoTestStep = SERVO_TEST_STEPS;
size_t servoTestLength = SERVO_TEST_STEPS;
const uint16_t *servoTestPulses = SERVO_TEST_US;
uint32_t servoTestChangedAt = 0;
bool stripEnabled = true;
uint32_t lastStripColors[STORED_DAYS]{};

void showStripStatus() {
  if (powerTestMode || (!awake && !demoMode) || !stripEnabled || stripTestStep < STRIP_TEST_STEPS) return;

  constexpr uint32_t dryColor = 0xFF3300;
  constexpr uint32_t moistColor = 0x00C040;
  constexpr uint32_t calibrationColor = 0xC08000;
  uint32_t colors[STORED_DAYS]{};
  const uint32_t today = localDay(time(nullptr));
  for (int i = 0; i < WEEK_DAYS; ++i) {
    if (demoMode) {
      colors[i] = DEMO_RAW[i] < 500 ? dryColor : moistColor;
    } else if (today && calibrated()) {
      const uint16_t raw = dailyMedian(today - WEEK_DAYS + i);
      if (raw) colors[i] = moistureScore(raw) < targets.waterBelow ? dryColor : moistColor;
    }
  }
  switch (soilState()) {
    case SoilState::NoReading: break;
    case SoilState::Calibrate: colors[WEEK_DAYS] = calibrationColor; break;
    case SoilState::Dry: colors[WEEK_DAYS] = dryColor; break;
    case SoilState::MoistEnough: colors[WEEK_DAYS] = moistColor; break;
  }

  if (memcmp(lastStripColors, colors, sizeof(colors)) == 0) return;
  memcpy(lastStripColors, colors, sizeof(colors));
  for (int i = 0; i < STORED_DAYS; ++i) strip.setPixelColor(i, colors[i]);
  strip.show();
}

void showStripTestColor(uint32_t now) {
  strip.clear();
  if (stripTestStep < STRIP_COLOR_STEPS) {
    strip.setPixelColor(0, STRIP_TEST_COLORS[stripTestStep]);
  } else {
    strip.setPixelColor(stripTestStep - STRIP_COLOR_STEPS, STRIP_TEST_COLORS[1]);
  }
  strip.show();
  stripTestChangedAt = now;
}

void stopStripTest() {
  stripTestStep = STRIP_TEST_STEPS;
  memset(lastStripColors, 0, sizeof(lastStripColors));
  strip.clear();
  strip.show();
}

void startStripTest() {
  stripTestStep = 0;
  showStripTestColor(millis());
  Serial.println("LED TEST | GPIO9 | red/green/blue, then pixels 1-8 | one pixel at a time");
}

void pollStripTest(uint32_t now) {
  if (stripTestStep == STRIP_TEST_STEPS || now - stripTestChangedAt < STRIP_TEST_STEP_MS) return;
  if (++stripTestStep == STRIP_TEST_STEPS) {
    stopStripTest();
    Serial.println("LED TEST done");
    showStripStatus();
  } else {
    showStripTestColor(now);
  }
}

void stopServoTest() {
  servoTestStep = servoTestLength;
  if (servoReady) {
    ledcDetach(SERVO_PIN);
    servoReady = false;
  }
  appliedServoUs = 0;
  targetServoUs = 0;
  manualServoUs = 0;
}

void enterPowerTest() {
  projectTest = ProjectTest::Idle;
  powerTestMode = true;
  awake = false;
  setBuzzer(0);
  showPage(Page::Sleep, 0);
  stopStripTest();
  stopServoTest();
}

uint32_t secondsUntilNextSample() {
  const uint32_t uptime = loggingUptime(time(nullptr));
  return LOG_INTERVAL_SECONDS - uptime % LOG_INTERVAL_SECONDS + 1;
}

bool armSampleWakeup() {
  return esp_sleep_enable_timer_wakeup(uint64_t(secondsUntilNextSample()) * 1000000ULL) == ESP_OK;
}

bool armTouchWakeup() {
  if (!touchRead(TOUCH_PIN)) return false;
  touchSleepWakeUpEnable(TOUCH_PIN, TOUCH_WAKE_DELTA);
  return esp_sleep_enable_touchpad_wakeup() == ESP_OK;
}

void holdSleepOutputsLow() {
  for (const int pin : {SERVO_PIN, BUZZER_PIN, STRIP_PIN}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    gpio_hold_en(static_cast<gpio_num_t>(pin));
  }
  gpio_deep_sleep_hold_en();
}

void releaseSleepOutputs() {
  gpio_deep_sleep_hold_dis();
  for (const int pin : {SERVO_PIN, BUZZER_PIN, STRIP_PIN}) {
    gpio_hold_dis(static_cast<gpio_num_t>(pin));
  }
}

void sleepNow() {
  if (lightAddress) {
    Wire.beginTransmission(lightAddress);
    Wire.write(BH1750_POWER_DOWN);
    Wire.endTransmission();
  }
  Wire.end();
  if (storageReady) storage.end();
  holdSleepOutputsLow();
  Serial.flush();
  esp_deep_sleep_start();
}

bool armSleepWakeups() {
  return esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL) == ESP_OK &&
         armTouchWakeup() && armSampleWakeup();
}

void enterRequestedSleep() {
  sleepRequested = false;
  sampleSensors();
  archiveReadings();
  if (usbHostActive(millis())) return;
  if (touchRead(TOUCH_PIN) >= TOUCH_RELEASE_THRESHOLD || !armSleepWakeups()) {
    Serial.println("Sleep postponed. Check the foil connection or release the foil.");
    return;
  }
  awake = false;
  setBuzzer(0);
  if (buzzerReady) ledcDetach(BUZZER_PIN);
  stopStripTest();
  stopServoTest();
  showPage(Page::Sleep, 0);
  if (webReady) {
    webServer.stop();
    webReady = false;
  }
  WiFi.mode(WIFI_OFF);
  Serial.println("SLEEP | Hourly logging active | Touch the foil to wake");
  sleepNow();
}

void showServoTestPulse(uint32_t now) {
  const uint16_t pulse = servoTestPulses[servoTestStep];
  if (!writeServoPulse(pulse)) {
    stopServoTest();
    Serial.println("SERVO TEST | PWM failed");
    return;
  }
  Serial.printf("SERVO TEST | GPIO%d | %u us\n", SERVO_PIN, unsigned(pulse));
  servoTestChangedAt = now;
}

void pollServoTest(uint32_t now) {
  if (servoTestStep == servoTestLength || now - servoTestChangedAt < SERVO_TEST_STEP_MS) return;
  if (++servoTestStep == servoTestLength) {
    stopServoTest();
    Serial.println("SERVO TEST done | PWM off");
  } else {
    showServoTestPulse(now);
  }
}

void startServoTest(bool allPositions) {
  servoTestPulses = allPositions ? projectServoUs : SERVO_TEST_US;
  servoTestLength = allPositions ? DIAL_TEST_STEPS : SERVO_TEST_STEPS;
  servoTestStep = servoTestLength;
  servoReady = ledcAttach(SERVO_PIN, 50, 14);
  if (servoReady) {
    servoTestStep = 0;
    showServoTestPulse(millis());
  } else {
    Serial.println("SERVO TEST | PWM attach failed on GPIO6");
  }
}

void showOledTest() {
  const uint8_t address = initOled();
  if (!address) {
    Serial.println("OLED TEST | no SSD1306 at 0x3C or 0x3D | try I2C SCAN");
    return;
  }
  awake = false;
  // Hold this frame until the next display command or touch event.
  displayedPage = Page::Sleep;
  setBuzzer(0);
  oled.clearDisplay();
  oled.drawRect(0, 0, oled.width(), oled.height(), SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(11, 15);
  oled.print("OLED TEST");
  oled.setTextSize(1);
  oled.setCursor(49, 40);
  oled.print("0x");
  oled.print(address, HEX);
  oled.display();
  Serial.printf("OLED TEST | detected 0x%02X | test frame sent\n", unsigned(address));
}

void enableApp() {
  if (!powerTestMode) return;
  projectTest = ProjectTest::Idle;
  stopServoTest();
  stopStripTest();
  setBuzzer(0);
  powerTestMode = false;
  holdManualPointer = false;
  idleSince = millis();
  lastSensorSampleAt = idleSince;
  showPage(Page::Sleep, 0);
  Serial.println("APP | PlantWeekDisplay | touch foil to start");

}

void moveServoManual(long pulse) {
  if (pulse < SERVO_CAL_MIN_US || pulse > SERVO_CAL_MAX_US) {
    Serial.printf("SERVO US | enter %u-%u us\n", unsigned(SERVO_CAL_MIN_US), unsigned(SERVO_CAL_MAX_US));
    return;
  }
  const bool extendingRange =
      (pulse < SERVO_STANDARD_MIN_US && (!manualServoUs || pulse < manualServoUs)) ||
      (pulse > SERVO_STANDARD_MAX_US && (!manualServoUs || pulse > manualServoUs));
  if (extendingRange && (!manualServoUs || labs(pulse - manualServoUs) > SERVO_EXTENDED_STEP_US)) {
    Serial.println("SERVO US | start at 1000 or 2000, then extend by up to 50 us per command");
    return;
  }
  if (!manualServoUs) {
    enterPowerTest();
    servoReady = ledcAttach(SERVO_PIN, 50, 14);
  }
  if (!writeServoPulse(uint16_t(pulse))) {
    stopServoTest();
    Serial.println("SERVO US | PWM unavailable");
    return;
  }
  manualServoUs = uint16_t(pulse);
  Serial.printf("SERVO US | hold %u us\n", unsigned(manualServoUs));
}

void markServoPosition(int mark) {
  if (!manualServoUs) {
    Serial.println("Move the pointer with SERVO US first.");
    return;
  }
  if (mark == 1) pendingServoCal.left = manualServoUs;
  else if (mark == 4) pendingServoCal.middle = manualServoUs;
  else pendingServoCal.right = manualServoUs;
  Serial.printf("SERVO MARK %d | %u us\n", mark, unsigned(manualServoUs));
}

void saveServoCalibration() {
  if (!validServoCalibration(pendingServoCal)) {
    Serial.println("Set SERVO LEFT and SERVO RIGHT on opposite sides of the middle pulse.");
    return;
  }
  const bool saved = storageReady &&
      storage.putBytes(SERVO_CAL_KEY, &pendingServoCal, sizeof(pendingServoCal)) == sizeof(pendingServoCal);
  applyServoCalibration(pendingServoCal);
  Serial.println(saved ? "Servo calibration saved" : "Servo calibration in RAM only | flash write failed");
  for (int i = 0; i < DIAL_SLOTS; ++i) {
    Serial.printf("P%d | %u us\n", i + 1, unsigned(pointerUs[i]));
  }
  enableApp();
}

bool checkFlashStorage() {
  if (!storageReady) return false;
  constexpr char key[] = "test-write";
  constexpr uint32_t marker = 0x504C414EU;
  const bool verified = storage.putUInt(key, marker) == sizeof(marker) &&
                        storage.getUInt(key, 0) == marker;
  const bool cleared = !storage.isKey(key) || storage.remove(key);
  return verified && cleared;
}

void startProjectTest() {
  enterPowerTest();
  Serial.println("PROJECT TEST | verify OLED, LEDs, servo and buzzer in person");
  initSensors();
  scanI2c();
  Serial.printf("DATA STORAGE | flash write/read: %s\n", checkFlashStorage() ? "OK" : "failed");
  showOledTest();
  projectTouchSeen = false;
  projectTest = ProjectTest::Oled;
  projectStageAt = millis();
  projectSampleAt = projectStageAt;
}

bool touchPressed(uint32_t now);

void pollProjectTest(uint32_t now) {
  if (projectTest == ProjectTest::Idle) return;
  if (now - projectSampleAt >= SENSOR_SAMPLE_MS) {
    projectSampleAt = now;
    sampleSensors();
    printReadings();
  }
  const uint32_t elapsed = now - projectStageAt;
  switch (projectTest) {
    case ProjectTest::Oled:
      if (elapsed < 1500) return;
      startStripTest();
      projectTest = ProjectTest::Strip;
      return;
    case ProjectTest::Strip:
      if (stripTestStep != STRIP_TEST_STEPS) return;
      startServoTest(true);
      projectTest = ProjectTest::Servo;
      return;
    case ProjectTest::Servo:
      if (servoTestStep != servoTestLength) return;
      if (buzzerReady) setBuzzer(1568);
      Serial.println(buzzerReady ? "BUZZER TEST | GPIO7 | listen for a short beep"
                                 : "BUZZER TEST | PWM unavailable");
      projectTest = ProjectTest::Buzzer;
      projectStageAt = now;
      return;
    case ProjectTest::Buzzer:
      if (elapsed < 250) return;
      setBuzzer(0);
      Serial.println("TOUCH TEST | touch the leaf within 12 seconds");
      projectTest = ProjectTest::Touch;
      projectStageAt = now;
      return;
    case ProjectTest::Touch:
      if (touchPressed(now)) projectTouchSeen = true;
      if (!projectTouchSeen && elapsed < PROJECT_TOUCH_MS) return;
      Serial.println(projectTouchSeen ? "TOUCH TEST | press detected" : "TOUCH TEST | no press detected");
      Serial.println("PROJECT TEST done | live data collection resumes");
      demoMode = false;
      enableApp();
      return;
    case ProjectTest::Idle:
      return;
  }
}

void runCommand(const char *command) {
  if (!strcasecmp(command, "I2C SCAN")) return scanI2c();
  if (!strcasecmp(command, "OLED TEST")) return showOledTest();
  if (!strcasecmp(command, "PROJECT TEST")) return startProjectTest();
  if (!strcasecmp(command, "DATA")) return printData();
  if (!strcasecmp(command, "SLEEP") || !strcasecmp(command, "SLEEP NOW") ||
      !strcasecmp(command, "SLEEP LOG")) {
    if (const char *reason = requestSleep()) Serial.println(reason);
    return;
  }
  if (!strcasecmp(command, "SERVO CENTER")) return moveServoManual(SERVO_CENTER_US);
  if (!strncasecmp(command, "SERVO US ", 9)) {
    char *end = nullptr;
    const long pulse = strtol(command + 9, &end, 10);
    if (end == command + 9 || *end) {
      Serial.println("Use SERVO US 1500 (pulse in microseconds).");
      return;
    }
    return moveServoManual(pulse);
  }
  if (!strcasecmp(command, "SERVO LEFT")) return markServoPosition(1);
  if (!strcasecmp(command, "SERVO MID")) return markServoPosition(4);
  if (!strcasecmp(command, "SERVO RIGHT")) return markServoPosition(7);
  if (!strcasecmp(command, "SERVO SAVE")) return saveServoCalibration();
  uint8_t batteryMode = 0;
  if (!strcasecmp(command, "BAT LED")) batteryMode = BATTERY_LED_TEST;
  else if (!strcasecmp(command, "BAT SERVO")) batteryMode = BATTERY_SERVO_TEST;
  else if (!strcasecmp(command, "BAT APP")) batteryMode = BATTERY_APP;
  else if (!strcasecmp(command, "BAT DEMO")) batteryMode = BATTERY_DEMO;
  else if (!strcasecmp(command, "BAT TEST")) batteryMode = BATTERY_PROJECT_TEST;
  if (batteryMode) {
    if (storageReady && storage.putUChar(BATTERY_TEST_KEY, batteryMode) == sizeof(batteryMode)) {
      Serial.printf("Battery mode armed | %s | next boot\n", command);
    } else {
      Serial.println("Battery test not armed | flash storage unavailable");
    }
    return;
  }
  if (!strcasecmp(command, "BAT CANCEL")) {
    const bool cleared = storageReady &&
        (!storage.isKey(BATTERY_TEST_KEY) || storage.remove(BATTERY_TEST_KEY));
    Serial.println(cleared ? "Battery test canceled" : "Could not clear battery test");
    return;
  }
  if (!strcasecmp(command, "SERVO TEST")) {
    enterPowerTest();
    startServoTest(false);
    return;
  }
  if (!strcasecmp(command, "POWER TEST") || !strcasecmp(command, "STOP")) {
    enterPowerTest();
    Serial.println("POWER TEST | LED TEST, SERVO TEST, STOP, APP");
    return;
  }
  if (!strcasecmp(command, "APP")) {
    if (powerTestMode) enableApp();
    else Serial.println("APP | PlantWeekDisplay");
    return;
  }
  if (projectTest != ProjectTest::Idle) {
    Serial.println("PROJECT TEST running | STOP to cancel");
    return;
  }
  if (powerTestMode && (!strcasecmp(command, "L") || !strncasecmp(command, "LED ", 4))) {
    stopServoTest();
  }
  if (!strcasecmp(command, "L") || !strcasecmp(command, "LED TEST")) return startStripTest();
  if (!strcasecmp(command, "LED OFF")) {
    stripEnabled = false;
    stopStripTest();
    Serial.println("LED OFF | GPIO9");
    return;
  }
  if (!strcasecmp(command, "LED SHOW")) {
    if (powerTestMode) {
      Serial.println("Send APP to show the plant history.");
      return;
    }
    stripEnabled = true;
    stopStripTest();
    showStripStatus();
    return;
  }
  if (!strcasecmp(command, "LED RGB") || !strcasecmp(command, "LED RGBW")) {
    const bool rgbw = !strcasecmp(command, "LED RGBW");
    strip.updateType((rgbw ? NEO_GRBW : NEO_GRB) + NEO_KHZ800);
    Serial.println(rgbw ? "Strip format: RGBW" : "Strip format: RGB");
    return startStripTest();
  }
  if (powerTestMode) {
    Serial.println("POWER TEST | LED TEST, SERVO TEST, STOP, APP");
    Serial.println("Pointer setup: SERVO CENTER, SERVO US, SERVO LEFT, SERVO MID, SERVO RIGHT, SERVO SAVE");
    Serial.println("Display checks: OLED TEST, I2C SCAN");
    Serial.println("Web: join PlantWeek | http://192.168.4.1 | automatic hourly logging");
    Serial.println("Next boot: BAT LED, BAT SERVO, BAT APP, BAT DEMO, BAT TEST, BAT CANCEL");
    return;
  }
  if (!strcmp(command, "1")) return captureSoilReference(true);
  if (!strcmp(command, "2")) return captureSoilReference(false);
  if (!strcasecmp(command, "WEEK")) return printWeek();
  if (!strncasecmp(command, "TIME ", 5)) {
    Serial.println(setLocalClock(command + 5) ? "Clock set" : "Use TIME YYYY-MM-DD HH:MM (local UK time)");
    return;
  }
  if (!strcasecmp(command, "DEMO") || !strcasecmp(command, "LIVE")) {
    demoMode = !strcasecmp(command, "DEMO");
    holdManualPointer = false;
    refreshSoilDial();
    awake = false;
    setBuzzer(0);
    showPage(Page::Sleep, 0);
    showStripStatus();
    Serial.println(demoMode ? "DEMO ready. Touch leaf or send VIEW." : "Live history enabled.");
    return;
  }
  if (!strcasecmp(command, "VIEW")) return startTouchScene();
  if (!strcasecmp(command, "GAUGE AUTO")) {
    holdManualPointer = false;
    targetServoUs = 0;
    refreshSoilDial();
    return;
  }
  if (!strncasecmp(command, "GAUGE ", 6)) {
    char *end = nullptr;
    const long score = strtol(command + 6, &end, 10);
    if (end == command + 6 || *end || score < 0 || score > 100) {
      Serial.println("Use GAUGE 0 through GAUGE 100, or GAUGE AUTO.");
      return;
    }
    if (!servoReady) servoReady = ledcAttach(SERVO_PIN, 50, 14);
    if (!servoReady) {
      Serial.println("GAUGE | PWM unavailable");
      return;
    }
    holdManualPointer = true;
    targetServoUs = dialPulseForScore(int(score));
    Serial.printf("GAUGE | test score %ld | %u us\n", score, unsigned(targetServoUs));
    return;
  }
  if ((command[0] == 'P' || command[0] == 'p') && command[1] >= '1' &&
      command[1] <= '7' && command[2] == '\0') {
    const int position = command[1] - '1';
    if (!servoReady) servoReady = ledcAttach(SERVO_PIN, 50, 14);
    if (!servoReady) {
      Serial.println("Pointer | PWM unavailable");
      return;
    }
    holdManualPointer = true;
    targetServoUs = pointerUs[position];
    Serial.printf("Pointer %d: %u us\n", position + 1, unsigned(targetServoUs));
    return;
  }
  if (!strcasecmp(command, "H")) {
    startScene(Mood::Happy, "HAPPY");
  } else if (!strcasecmp(command, "T")) {
    startScene(Mood::Thirsty, "THIRSTY");
  } else if (!strcasecmp(command, "N") || !strcasecmp(command, "D")) {
    startScene(Mood::Neutral, "NEUTRAL");
  } else {
    if (strcasecmp(command, "HELP")) Serial.printf("Unknown command: [%s]\n", command);
    Serial.println("Commands: PROJECT TEST, DATA, 1, 2, H, T, N, P1-P7, TIME, DEMO, LIVE, VIEW, WEEK");
    Serial.println("Gauge: GAUGE <0-100>, GAUGE AUTO, P1-P7");
    Serial.println("Strip: L (LED TEST), LED SHOW, LED OFF, LED RGB, LED RGBW");
    Serial.println("Power checks: SLEEP, POWER TEST, SERVO TEST, STOP, APP");
    Serial.println("Pointer setup: SERVO CENTER, SERVO US, SERVO LEFT, SERVO MID, SERVO RIGHT, SERVO SAVE");
    Serial.println("Display checks: OLED TEST, I2C SCAN");
    Serial.println("Next boot: BAT LED, BAT SERVO, BAT APP, BAT DEMO, BAT TEST, BAT CANCEL");
  }
}

void pollSerial() {
  static char command[48];
  static size_t length = 0;
  static bool overflow = false;
  while (Serial.available()) {
    const char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (length && !overflow) {
        while (length && isspace(static_cast<unsigned char>(command[length - 1]))) --length;
        command[length] = '\0';
        const char *start = command;
        while (isspace(static_cast<unsigned char>(*start))) ++start;
        if (*start) {
          idleSince = millis();
          runCommand(start);
        }
      }
      length = 0;
      overflow = false;
      if (sleepRequested) return;
    } else if (length < sizeof(command) - 1) {
      command[length++] = ch;
    } else {
      overflow = true;
    }
  }
}

bool touchPressed(uint32_t now) {
  static uint32_t lastSampleAt = 0;
  static uint8_t changedSamples = 0;

  if (now - lastSampleAt < TOUCH_SAMPLE_MS) return false;
  lastSampleAt = now;

  const uint32_t value = touchRead(TOUCH_PIN);
  const bool nextHeld = touchHeld ? value > TOUCH_RELEASE_THRESHOLD
                                  : value >= TOUCH_PRESS_THRESHOLD;
  if (nextHeld == touchHeld) {
    changedSamples = 0;
    return false;
  }

  if (++changedSamples < TOUCH_STABLE_SAMPLES) return false;
  changedSamples = 0;
  touchHeld = nextHeld;
  return touchHeld;
}

void setup() {
  Serial.begin(115200);
  setenv("TZ", TIME_ZONE, 1);
  tzset();
  if (loggingOrigin < 0) loggingOrigin = time(nullptr);
  loadHistory();
  loadServoCalibration();
  loadPlantTargets();
  Wire.begin(SDA_PIN, SCL_PIN, 100000);
  const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
  bool wokeByTouch = wakeCause == ESP_SLEEP_WAKEUP_TOUCHPAD;
  // The powered OLED retains the sleep frame throughout a timed logging wake.
  if (wakeCause == ESP_SLEEP_WAKEUP_TIMER) {
    wokeByTouch = touchRead(TOUCH_PIN) >= TOUCH_PRESS_THRESHOLD;
    initSensors(true);
    if (lightAddress) delay(200);
    sampleSensors();
    archiveReadings();
    wokeByTouch = wokeByTouch || touchRead(TOUCH_PIN) >= TOUCH_PRESS_THRESHOLD;
    if (!wokeByTouch && !usbHostActive(millis()) && armSleepWakeups()) sleepNow();
  }
  releaseSleepOutputs();
  const uint8_t oledAddress = initOled();

  buzzerReady = ledcAttach(BUZZER_PIN, 2500, 8);
  if (buzzerReady) ledcWriteTone(BUZZER_PIN, 0);
  initSensors();
  Serial.printf("OLED=%s | soil_0x36=%s | light=%s | buzzer=%s\n",
                oledReady ? "OK" : "missing", soilReady ? "OK" : "missing",
                lightAddress ? "OK" : "missing", buzzerReady ? "OK" : "PWM failed");
  if (lightAddress) Serial.printf("BH1750 address: 0x%02X\n", unsigned(lightAddress));
  else Serial.println("BH1750 not detected at 0x23 or 0x5C");
  if (oledAddress) Serial.printf("OLED address: 0x%02X\n", unsigned(oledAddress));
  Serial.println("115200 + New Line | PROJECT TEST, DATA, SLEEP, HELP");
  Serial.println("Display checks: OLED TEST, I2C SCAN");
  Serial.println("Next boot: BAT LED, BAT SERVO, BAT APP, BAT DEMO, BAT TEST, BAT CANCEL");
  lastSensorSampleAt = millis();
  showPage(Page::Sleep, 0);
  strip.begin();
  strip.setBrightness(STRIP_TEST_BRIGHTNESS);
  stopStripTest();
  startPlantWeb();
  if (storageReady) {
    const uint8_t test = storage.getUChar(BATTERY_TEST_KEY, 0);
    if (test >= BATTERY_LED_TEST && test <= BATTERY_PROJECT_TEST) {
      // Consume the request before activating outputs so a reset cannot rerun it.
      if (storage.remove(BATTERY_TEST_KEY)) {
        delay(1500);
        if (test == BATTERY_LED_TEST) {
          runCommand("LED TEST");
        } else if (test == BATTERY_SERVO_TEST) {
          runCommand("SERVO TEST");
        } else if (test == BATTERY_PROJECT_TEST) {
          startProjectTest();
        } else {
          runCommand("APP");
          if (test == BATTERY_DEMO) runCommand("DEMO");
          runCommand("VIEW");
        }
        return;
      } else {
        Serial.println("Battery test skipped | could not clear one-shot request");
      }
    }
  }
  if (wokeByTouch) {
    if (lightAddress) delay(200);
    sampleSensors();
    archiveReadings();
    touchHeld = true;
  }
  enableApp();
  if (wokeByTouch) {
    startTouchScene();
    showStripStatus();
  }
}

void loop() {
  const bool usbConnected = usbHostActive(millis());
  pollSerial();
  if (sleepRequested) {
    enterRequestedSleep();
    return;
  }
  if (webReady) webServer.handleClient();
  const uint32_t testTime = millis();
  pollStripTest(testTime);
  if (powerTestMode) {
    pollServoTest(testTime);
    pollProjectTest(testTime);
    delay(2);
    return;
  }
  const uint32_t sampleAt = millis();
  const bool sensorUpdated = sampleAt - lastSensorSampleAt >= SENSOR_SAMPLE_MS;
  if (sensorUpdated) {
    lastSensorSampleAt = sampleAt;
    sampleSensors();
    refreshSoilDial();
    archiveReadings();
    showStripStatus();
    printReadings();
  }
  if (touchPressed(millis())) startTouchScene();
  const uint32_t now = millis();
  pollSoilDial(now);
  if (awake) {
    const uint32_t age = now - sceneStartedAt;
    setBuzzer(age < FACE_MS ? soundFrequency(mood, age) : 0);

    Page page = Page::Values;
    if (age < FACE_MS) {
      page = Page::Face;
    } else if (age >= FACE_MS + VALUES_MS) {
      awake = false;
      setBuzzer(0);
      stopStripTest();
      stopServoTest();
      idleSince = now - STARTUP_WINDOW_MS;
      page = Page::Sleep;
    }

    if (page != displayedPage || (page == Page::Values && sensorUpdated) ||
        (page == Page::Face && now - lastFrameAt >= FRAME_MS)) {
      lastFrameAt = now;
      showPage(page, age);
    }
  }
  if (!usbConnected && !awake && !demoMode && stripTestStep == STRIP_TEST_STEPS &&
      now - idleSince >= STARTUP_WINDOW_MS && int32_t(now - nextSleepAttempt) >= 0) {
    nextSleepAttempt = now + 2000;
    if (const char *reason = requestSleep()) Serial.println(reason);
  }
  delay(2);
}
