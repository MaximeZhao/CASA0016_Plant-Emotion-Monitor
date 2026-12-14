#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_seesaw.h>
#include <BH1750.h>
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
#include <sys/time.h>

constexpr int SDA_PIN = 4;
constexpr int SCL_PIN = 5;
constexpr int BUZZER_PIN = 7;
constexpr int SERVO_PIN = 6;
constexpr int WEEK_DAYS = 7;
constexpr int STORED_DAYS = WEEK_DAYS + 1;  // Seven completed days plus today.
constexpr uint16_t POINTER_US[WEEK_DAYS] = {1300, 1367, 1433, 1500, 1567, 1633, 1700};
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
constexpr char TIME_ZONE[] = "GMT0BST,M3.5.0/1,M10.5.0";
constexpr uint32_t LOG_INTERVAL_SECONDS = 15 * 60;
constexpr int MAX_DAILY_SAMPLES = 100;  // Includes a 25-hour UK clock-change day.
constexpr long SECONDS_PER_DAY = 86400;
constexpr uint8_t SOIL_ADDRESS = 0x36;
constexpr uint8_t LIGHT_ADDRESS = 0x23;
constexpr uint32_t SENSOR_SAMPLE_MS = 1000;
constexpr int MIN_CALIBRATION_SPAN = 20;
constexpr uint8_t TOUCH_PIN = 8;
constexpr uint32_t TOUCH_PRESS_THRESHOLD = 80000;
constexpr uint32_t TOUCH_RELEASE_THRESHOLD = 65000;
constexpr uint32_t TOUCH_SAMPLE_MS = 20;
constexpr uint8_t TOUCH_STABLE_SAMPLES = 3;

constexpr uint32_t FACE_MS = 4000;
constexpr uint32_t TEXT_MS = 3000;
constexpr uint32_t HISTORY_MS = 5000;
constexpr uint32_t VALUES_MS = 180000;
constexpr uint32_t FRAME_MS = 75;
constexpr uint32_t SLIDE_STEP_MS = 30;

// Use the library's normal 400 kHz OLED transfers and restore 100 kHz after.
Adafruit_SSD1306 oled(128, 64, &Wire, -1, 400000UL, 100000UL);
Adafruit_seesaw soil(&Wire);
BH1750 light;
Preferences storage;

enum class Mood { Happy, Thirsty, Neutral };
enum class Page { Sleep, Face, Text, History, Values };
enum class SoilState { NoReading, Calibrate, Dry, MoistEnough };
SoilState soilState();

struct DayReadings {
  uint32_t day;
  uint32_t lastBucket;
  uint16_t count;
  uint16_t samples[MAX_DAILY_SAMPLES];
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
bool oledReady = false;
bool buzzerReady = false;
bool soilReady = false;
bool lightReady = false;
bool soilValid = false;
uint16_t soilRaw = 0;
uint16_t dryReference = 0;
uint16_t moistReference = 0;
float probeTemperature = NAN;
float lightLux = NAN;
uint32_t lastSensorSampleAt = 0;
uint32_t sceneStartedAt = 0;
uint32_t lastFrameAt = 0;
uint32_t currentFrequency = 0;
DayReadings daily[STORED_DAYS]{};
bool storageReady = false;
bool servoReady = false;
bool demoMode = false;
bool showWeek = false;
int pointerPosition = -1;
int selectedPosition = -1;
uint32_t selectedDay = 0;
uint16_t selectedMedian = 0;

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
  const uint32_t refs = storage.getUInt("cal", 0);
  dryReference = refs >> 16;
  moistReference = refs & 0xFFFF;
  for (int i = 0; i < STORED_DAYS; ++i) {
    char key[4];
    snprintf(key, sizeof(key), "d%d", i);
    if (storage.getBytesLength(key) == sizeof(DayReadings)) {
      storage.getBytes(key, &daily[i], sizeof(DayReadings));
      if (daily[i].count > MAX_DAILY_SAMPLES) daily[i] = {};
    }
  }
}

void archiveSoil() {
  if (!soilValid || demoMode) return;
  const time_t now = time(nullptr);
  const uint32_t day = localDay(now);
  if (!day) return;
  const int slot = day % STORED_DAYS;
  DayReadings &record = daily[slot];
  const uint32_t bucket = now / LOG_INTERVAL_SECONDS;
  if (record.day > day || (record.day == day && record.lastBucket >= bucket)) return;
  if (record.day != day) record = {day, 0, 0, {}};
  if (record.count == MAX_DAILY_SAMPLES) return;
  record.samples[record.count++] = soilRaw;
  record.lastBucket = bucket;
  if (storageReady) {
    char key[4];
    snprintf(key, sizeof(key), "d%d", slot);
    if (storage.putBytes(key, &record, sizeof(record)) != sizeof(record)) {
      Serial.println("Could not save history to flash");
    }
  }
}

uint16_t dailyMedian(uint32_t day) {
  if (!day) return 0;
  const DayReadings &record = daily[day % STORED_DAYS];
  if (record.day != day || !record.count) return 0;
  uint16_t sorted[MAX_DAILY_SAMPLES];
  std::copy_n(record.samples, record.count, sorted);
  std::sort(sorted, sorted + record.count);
  const int upper = record.count / 2;
  return (uint32_t(sorted[upper]) + sorted[(record.count - 1) / 2]) / 2;
}

constexpr uint16_t DEMO_RAW[WEEK_DAYS] = {680, 650, 480, 320, 390, 470, 650};

void pointTo(int position) {
  if (!servoReady || position < 0 || position >= WEEK_DAYS || position == pointerPosition) return;
  // 50 Hz, 14-bit PWM. Use the mechanical positions you measured.
  const uint32_t duty = (uint32_t(POINTER_US[position]) * 16384 + 10000) / 20000;
  if (ledcWrite(SERVO_PIN, duty)) pointerPosition = position;
}

void selectDriestDay() {
  selectedPosition = -1;
  selectedDay = 0;
  selectedMedian = 0;
  const uint32_t today = localDay(time(nullptr));
  if (!demoMode && (!today || !calibrated())) return;
  for (int i = 0; i < WEEK_DAYS; ++i) {
    const uint32_t day = today ? today - WEEK_DAYS + i : 0;
    const uint16_t raw = demoMode ? DEMO_RAW[i] : dailyMedian(day);
    if (!raw) continue;
    // Compare unrounded raw values in the calibrated direction.
    const bool lowerIsDrier = demoMode || moistReference > dryReference;
    if (selectedPosition < 0 || (lowerIsDrier ? raw < selectedMedian : raw > selectedMedian)) {
      selectedPosition = i;
      selectedMedian = raw;
      selectedDay = day;
    }
  }
  pointTo(selectedPosition);
  if (selectedPosition >= 0) {
    Serial.printf("DRIEST | slot=%d | median=%u%s\n", selectedPosition + 1,
                  unsigned(selectedMedian), demoMode ? " | DEMO" : "");
  }
}

bool responds(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

SoilState soilState() {
  if (!soilValid) return SoilState::NoReading;
  if (!calibrated()) return SoilState::Calibrate;
  return moistureScore(soilRaw) < 50 ? SoilState::Dry : SoilState::MoistEnough;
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
  lightLux = lightReady ? light.readLightLevel() : NAN;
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
  const timeval tv = {stamp, 0};
  return settimeofday(&tv, nullptr) == 0;
}

void printWeek() {
  const uint32_t today = localDay(time(nullptr));
  if (!today) {
    Serial.println("No date set. Use TIME YYYY-MM-DD HH:MM or configure Wi-Fi.");
    return;
  }
  Serial.println("date,soil_raw_median,samples");
  for (int i = 0; i < WEEK_DAYS; ++i) {
    const uint32_t day = today - WEEK_DAYS + i;
    char label[12];
    dateLabel(day, label, sizeof(label));
    const uint16_t raw = dailyMedian(day);
    if (raw) Serial.printf("%s,%u,%u\n", label, unsigned(raw), unsigned(daily[day % STORED_DAYS].count));
    else Serial.printf("%s,,0\n", label);
  }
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
  drawClosedEyes();
  oled.drawCircle(64, 45, 4, SSD1306_WHITE);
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

void drawMessage(Mood mood) {
  const char *title = "Happy!";
  const char *detail = "Moisture sufficient";

  if (mood == Mood::Thirsty) {
    title = "I'm\nthirsty";
    detail = "Check the soil";
  } else if (mood == Mood::Neutral) {
    title = "Checking";
    detail = soilStatus();
  }

  oled.setTextSize(2);
  oled.setCursor(4, 8);
  oled.print(title);

  oled.setTextSize(1);
  oled.setCursor(4, 47);
  oled.print(detail);
}

void drawValues() {
  oled.setTextSize(1);
  oled.setCursor(4, 6);
  oled.print(demoMode ? "LIVE SENSORS" : soilStatus());

  oled.setCursor(4, 21);
  oled.print("Soil raw: ");
  if (soilValid) oled.print(soilRaw);
  else oled.print("--");

  oled.setCursor(4, 36);
  oled.print("Light: ");
  if (isfinite(lightLux) && lightLux >= 0) {
    oled.print(lightLux, 0);
    oled.print(" lx");
  } else {
    oled.print("--");
  }

  oled.setCursor(4, 51);
  oled.print("Probe: ");
  if (isfinite(probeTemperature)) {
    oled.print(probeTemperature, 1);
    oled.print(" C");
  } else {
    oled.print("--");
  }
}

void drawHistory() {
  oled.setTextSize(1);
  oled.setCursor(4, 5);
  oled.print(demoMode ? "DEMO: DRIEST DAY" : "DRIEST DAY");
  oled.setCursor(4, 21);
  if (selectedPosition < 0) {
    oled.print(!localDay(time(nullptr)) ? "Set clock for history" :
               !calibrated() ? "Calibrate soil first" : "No completed days");
    return;
  }
  if (!demoMode) {
    char label[12];
    dateLabel(selectedDay, label, sizeof(label));
    oled.print(label);
    oled.print(" #");
  } else {
    oled.print("Day ");
  }
  oled.print(selectedPosition + 1);
  oled.setCursor(4, 38);
  oled.print("Soil median: ");
  oled.print(selectedMedian);
}

void showPage(Page page, uint32_t age) {
  displayedPage = page;
  if (!oledReady) return;

  oled.clearDisplay();
  switch (page) {
    case Page::Sleep: drawSleep(); break;
    case Page::Face: drawFace(mood, age); break;
    case Page::Text: drawMessage(mood); break;
    case Page::History: drawHistory(); break;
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
  showWeek = true;
  selectDriestDay();
  startScene(nextMood, "TOUCH");
}

void runCommand(const char *command) {
  if (!strcmp(command, "1")) return captureSoilReference(true);
  if (!strcmp(command, "2")) return captureSoilReference(false);
  if (!strcasecmp(command, "WEEK")) return printWeek();
  if (!strncasecmp(command, "TIME ", 5)) {
    Serial.println(setLocalClock(command + 5) ? "Clock set" : "Use TIME YYYY-MM-DD HH:MM (local UK time)");
    return;
  }
  if (!strcasecmp(command, "DEMO") || !strcasecmp(command, "LIVE")) {
    demoMode = !strcasecmp(command, "DEMO");
    awake = false;
    setBuzzer(0);
    showPage(Page::Sleep, 0);
    Serial.println(demoMode ? "DEMO ready. Touch leaf or send VIEW." : "Live history enabled.");
    return;
  }
  if (!strcasecmp(command, "VIEW")) return startTouchScene();
  if ((command[0] == 'P' || command[0] == 'p') && command[1] >= '1' &&
      command[1] <= '7' && command[2] == '\0') {
    const int position = command[1] - '1';
    pointTo(position);
    Serial.printf("Pointer %d: %u us%s\n", position + 1, unsigned(POINTER_US[position]),
                  pointerPosition == position ? "" : " (PWM unavailable)");
    return;
  }
  if (!strcasecmp(command, "H")) {
    showWeek = false;
    startScene(Mood::Happy, "HAPPY");
  } else if (!strcasecmp(command, "T")) {
    showWeek = false;
    startScene(Mood::Thirsty, "THIRSTY");
  } else if (!strcasecmp(command, "N") || !strcasecmp(command, "D")) {
    showWeek = false;
    startScene(Mood::Neutral, "NEUTRAL");
  } else {
    Serial.println("Commands: 1, 2, H, T, N, P1-P7, TIME, DEMO, LIVE, VIEW, WEEK");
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
        command[length] = '\0';
        runCommand(command);
      }
      length = 0;
      overflow = false;
    } else if (length < sizeof(command) - 1) {
      command[length++] = ch;
    } else {
      overflow = true;
    }
  }
}

void pollTouch(uint32_t now) {
  static uint32_t lastSampleAt = 0;
  static bool touchHeld = false;
  static uint8_t changedSamples = 0;

  if (now - lastSampleAt < TOUCH_SAMPLE_MS) return;
  lastSampleAt = now;

  const uint32_t value = touchRead(TOUCH_PIN);
  const bool nextHeld = touchHeld ? value > TOUCH_RELEASE_THRESHOLD
                                  : value >= TOUCH_PRESS_THRESHOLD;
  if (nextHeld == touchHeld) {
    changedSamples = 0;
    return;
  }

  if (++changedSamples < TOUCH_STABLE_SAMPLES) return;
  changedSamples = 0;
  touchHeld = nextHeld;
  if (touchHeld) startTouchScene();
}

void setup() {
  Serial.begin(115200);
  setenv("TZ", TIME_ZONE, 1);
  tzset();
  loadHistory();
  if (WIFI_SSID[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
  servoReady = ledcAttach(SERVO_PIN, 50, 14);
  Wire.begin(SDA_PIN, SCL_PIN, 100000);
  const uint8_t addresses[] = {0x3C, 0x3D};
  for (const uint8_t address : addresses) {
    if (responds(address)) {
      oledReady = oled.begin(SSD1306_SWITCHCAPVCC, address, false, false);
      if (oledReady) break;
    }
  }
  if (oledReady) {
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextWrap(false);
  }

  buzzerReady = ledcAttach(BUZZER_PIN, 2500, 8);
  if (buzzerReady) ledcWriteTone(BUZZER_PIN, 0);
  soilReady = responds(SOIL_ADDRESS) && soil.begin(SOIL_ADDRESS);
  lightReady = responds(LIGHT_ADDRESS) && light.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, LIGHT_ADDRESS, &Wire);
  Serial.printf("OLED=%s | soil_0x36=%s | light_0x23=%s | buzzer=%s\n",
                oledReady ? "OK" : "missing", soilReady ? "OK" : "missing",
                lightReady ? "OK" : "missing", buzzerReady ? "OK" : "PWM failed");
  Serial.println("115200 + New Line. 1/2 calibrate; DEMO, LIVE, VIEW, WEEK, TIME, P1-P7");
  lastSensorSampleAt = millis();
  showPage(Page::Sleep, 0);
}

void loop() {
  pollSerial();
  static bool ntpStarted = false;
  if (!ntpStarted && WIFI_SSID[0] && WiFi.status() == WL_CONNECTED) {
    configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");
    ntpStarted = true;
  }

  const uint32_t sampleAt = millis();
  const bool sensorUpdated = sampleAt - lastSensorSampleAt >= SENSOR_SAMPLE_MS;
  if (sensorUpdated) {
    lastSensorSampleAt = sampleAt;
    sampleSensors();
    archiveSoil();
    printReadings();
  }
  pollTouch(millis());
  const uint32_t now = millis();
  if (awake) {
    const uint32_t age = now - sceneStartedAt;
    setBuzzer(age < FACE_MS ? soundFrequency(mood, age) : 0);

    Page page = Page::Values;
    const uint32_t followUpMs = showWeek ? HISTORY_MS : TEXT_MS;
    if (age < FACE_MS) {
      page = Page::Face;
    } else if (age < FACE_MS + followUpMs) {
      page = showWeek ? Page::History : Page::Text;
    } else if (age >= FACE_MS + followUpMs + VALUES_MS) {
      awake = false;
      page = Page::Sleep;
    }

    if (page != displayedPage || (page == Page::Values && sensorUpdated) ||
        (page == Page::Face && now - lastFrameAt >= FRAME_MS)) {
      lastFrameAt = now;
      showPage(page, age);
    }
  }
  delay(2);
}
