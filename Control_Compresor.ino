#include <Arduino.h>
#include <EEPROM.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

// =====================================================
// CONTROL DE COMPRESOR - ESTADO ACTUAL DEL PROYECTO
// Placa: ESP32-WROOM-32
// Pantalla: ILI9341 SPI, 320 x 240 horizontal
// Sensor: 0-174 PSI, salida 0.5-4.5 V
// Salida lógica: GPIO17
// =====================================================

// TFT ILI9341
#define TFT_SCLK 18
#define TFT_MOSI 23
#define TFT_CS    5
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   21
Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);

// Joystick de 5 pulsadores, activos en LOW
#define BTN_UP     25
#define BTN_DOWN   26
#define BTN_LEFT   27
#define BTN_RIGHT  32
#define BTN_ENTER  33

// Sensor y salida
#define PRESSURE_ADC_PIN 34
#define COMPRESSOR_OUT   17

const float SENSOR_MIN_V = 0.50f;
const float SENSOR_MAX_V = 4.50f;
const float SENSOR_MAX_PSI = 174.0f;
const float DIVIDER_FACTOR = 1.50f; // divisor 10k/20k
const float SENSOR_FAULT_LOW_V = 0.25f;
const float SENSOR_FAULT_HIGH_V = 4.75f;

struct Settings {
  uint32_t signature;
  float startPsi;
  float stopPsi;
  float alarmPsi;
  float calibration;
  uint16_t minimumOffSeconds;
};

Settings settings;
const uint32_t SETTINGS_SIGNATURE = 0x43505231;
const float DEFAULT_START_PSI = 90.0f;
const float DEFAULT_STOP_PSI  = 100.0f;
const float DEFAULT_ALARM_PSI = 110.0f;
const uint16_t DEFAULT_MINIMUM_OFF_SECONDS = 10;

#define EEPROM_SIZE 64
#define EEPROM_ADDRESS 0

enum ScreenMode { MODE_MAIN, MODE_SETTINGS };
enum Parameter {
  PARAM_START,
  PARAM_STOP,
  PARAM_ALARM,
  PARAM_MINIMUM_OFF,
  PARAM_CALIBRATION,
  PARAM_COUNT
};

ScreenMode screenMode = MODE_MAIN;
Parameter selectedParameter = PARAM_START;

float pressurePsi = 0.0f;
float sensorVoltage = 0.0f;
bool compressorOn = false;
bool sensorFault = false;
bool overpressureAlarm = false;

unsigned long compressorOffTime = 0;
unsigned long lastSensorTime = 0;
unsigned long lastDisplayTime = 0;
const unsigned long SENSOR_INTERVAL_MS = 100;
const unsigned long DISPLAY_INTERVAL_MS = 500;
const unsigned long DEBOUNCE_MS = 300;

unsigned long lastUpTime = 0;
unsigned long lastDownTime = 0;
unsigned long lastLeftTime = 0;
unsigned long lastRightTime = 0;
unsigned long lastEnterTime = 0;

float lastDisplayedPressure = -999.0f;
float lastDisplayedStartPsi = -999.0f;
float lastDisplayedStopPsi = -999.0f;
float lastDisplayedAlarmPsi = -999.0f;
bool lastDisplayedCompressor = false;
bool lastDisplayedSensorFault = false;
bool lastDisplayedAlarm = false;
bool firstMainDisplay = true;

#define COLOR_DARK_GREY 0x4208

void loadDefaultSettings() {
  settings.signature = SETTINGS_SIGNATURE;
  settings.startPsi = DEFAULT_START_PSI;
  settings.stopPsi = DEFAULT_STOP_PSI;
  settings.alarmPsi = DEFAULT_ALARM_PSI;
  settings.calibration = 0.0f;
  settings.minimumOffSeconds = DEFAULT_MINIMUM_OFF_SECONDS;
}

bool settingsAreValid() {
  if (isnan(settings.startPsi) || isnan(settings.stopPsi) ||
      isnan(settings.alarmPsi) || isnan(settings.calibration)) return false;
  if (settings.startPsi < 0.0f || settings.startPsi > 160.0f) return false;
  if (settings.stopPsi < settings.startPsi + 2.0f || settings.stopPsi > 165.0f) return false;
  if (settings.alarmPsi < settings.stopPsi + 2.0f || settings.alarmPsi > SENSOR_MAX_PSI) return false;
  if (settings.minimumOffSeconds < 1 || settings.minimumOffSeconds > 300) return false;
  if (settings.calibration < -20.0f || settings.calibration > 20.0f) return false;
  return true;
}

void loadSettings() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(EEPROM_ADDRESS, settings);
  EEPROM.end();
  if (settings.signature != SETTINGS_SIGNATURE || !settingsAreValid()) loadDefaultSettings();
}

void saveSettings() {
  settings.signature = SETTINGS_SIGNATURE;
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(EEPROM_ADDRESS, settings);
  EEPROM.commit();
  EEPROM.end();
}

void setCompressor(bool state) {
  if (compressorOn == state) return;
  compressorOn = state;
  digitalWrite(COMPRESSOR_OUT, state ? HIGH : LOW);
  if (!state) compressorOffTime = millis();
}

float readPressureSample() {
  uint32_t adcMillivolts = analogReadMilliVolts(PRESSURE_ADC_PIN);
  float adcVoltage = adcMillivolts / 1000.0f;
  sensorVoltage = adcVoltage * DIVIDER_FACTOR;

  if (sensorVoltage < SENSOR_FAULT_LOW_V || sensorVoltage > SENSOR_FAULT_HIGH_V) {
    sensorFault = true;
    return 0.0f;
  }

  sensorFault = false;
  float pressure = (sensorVoltage - SENSOR_MIN_V) * SENSOR_MAX_PSI /
                   (SENSOR_MAX_V - SENSOR_MIN_V);
  pressure += settings.calibration;
  if (pressure < 0.0f) pressure = 0.0f;
  if (pressure > SENSOR_MAX_PSI) pressure = SENSOR_MAX_PSI;
  return pressure;
}

void updatePressure() {
  const int NUMBER_OF_SAMPLES = 16;
  float sum = 0.0f;
  int validSamples = 0;
  bool faultDetected = false;

  for (int i = 0; i < NUMBER_OF_SAMPLES; i++) {
    float sample = readPressureSample();
    if (sensorFault) faultDetected = true;
    else { sum += sample; validSamples++; }
    delayMicroseconds(300);
  }

  if (faultDetected || validSamples == 0) {
    sensorFault = true;
    return;
  }

  sensorFault = false;
  float average = sum / validSamples;
  static bool firstReading = true;
  if (firstReading) {
    pressurePsi = average;
    firstReading = false;
  } else {
    pressurePsi = 0.75f * pressurePsi + 0.25f * average;
  }
}

void updatePressureControl() {
  if (sensorFault) {
    overpressureAlarm = false;
    setCompressor(false);
    return;
  }

  if (pressurePsi >= settings.alarmPsi) {
    overpressureAlarm = true;
    setCompressor(false);
    return;
  }

  overpressureAlarm = false;

  if (compressorOn && pressurePsi >= settings.stopPsi) {
    setCompressor(false);
    return;
  }

  if (!compressorOn && pressurePsi <= settings.startPsi) {
    unsigned long requiredOffTime =
      (unsigned long)settings.minimumOffSeconds * 1000UL;
    if (millis() - compressorOffTime >= requiredOffTime) setCompressor(true);
  }
}

void drawMainScreen() {
  tft.fillScreen(ILI9341_BLACK);
  tft.fillRect(0, 0, 320, 35, ILI9341_NAVY);
  tft.setTextSize(2);
  tft.setTextColor(ILI9341_WHITE, ILI9341_NAVY);
  tft.setCursor(12, 9);
  tft.print("CONTROL DE COMPRESOR");

  tft.drawRoundRect(8, 45, 200, 105, 8, COLOR_DARK_GREY);
  tft.drawRoundRect(216, 45, 96, 105, 8, COLOR_DARK_GREY);
  tft.drawRoundRect(8, 158, 304, 72, 8, COLOR_DARK_GREY);

  tft.setTextSize(2);
  tft.setTextColor(ILI9341_CYAN, ILI9341_BLACK);
  tft.setCursor(23, 58); tft.print("PRESION");
  tft.setCursor(229, 58); tft.print("SALIDA");

  firstMainDisplay = true;
  lastDisplayedPressure = -999.0f;
  lastDisplayedStartPsi = -999.0f;
  lastDisplayedStopPsi = -999.0f;
  lastDisplayedAlarmPsi = -999.0f;
  lastDisplayedSensorFault = !sensorFault;
  lastDisplayedAlarm = !overpressureAlarm;
  lastDisplayedCompressor = !compressorOn;
}

void updateMainScreen() {
  bool pressureChanged = fabs(pressurePsi - lastDisplayedPressure) >= 0.1f;
  bool faultChanged = sensorFault != lastDisplayedSensorFault;
  bool alarmChanged = overpressureAlarm != lastDisplayedAlarm;

  if (firstMainDisplay || pressureChanged || faultChanged || alarmChanged) {
    tft.fillRect(20, 87, 180, 48, ILI9341_BLACK);
    if (sensorFault) {
      tft.setTextSize(3);
      tft.setTextColor(ILI9341_RED, ILI9341_BLACK);
      tft.setCursor(23, 95);
      tft.print("ERROR");
    } else {
      tft.setTextSize(4);
      tft.setTextColor(overpressureAlarm ? ILI9341_RED : ILI9341_WHITE, ILI9341_BLACK);
      char pressureText[16];
      snprintf(pressureText, sizeof(pressureText), "%5.1f", pressurePsi);
      tft.setCursor(22, 90);
      tft.print(pressureText);
      tft.setTextSize(2);
      tft.print(" PSI");
    }
    lastDisplayedPressure = pressurePsi;
    lastDisplayedSensorFault = sensorFault;
    lastDisplayedAlarm = overpressureAlarm;
  }

  if (firstMainDisplay || compressorOn != lastDisplayedCompressor || faultChanged || alarmChanged) {
    tft.fillRect(225, 90, 80, 45, ILI9341_BLACK);
    tft.setTextSize(3);
    tft.setCursor(229, 96);
    if (sensorFault || overpressureAlarm) {
      tft.setTextColor(ILI9341_RED, ILI9341_BLACK); tft.print("OFF");
    } else if (compressorOn) {
      tft.setTextColor(ILI9341_GREEN, ILI9341_BLACK); tft.print("ON ");
    } else {
      tft.setTextColor(ILI9341_YELLOW, ILI9341_BLACK); tft.print("OFF");
    }
    lastDisplayedCompressor = compressorOn;
  }

  if (firstMainDisplay || settings.startPsi != lastDisplayedStartPsi) {
    tft.fillRect(18, 166, 135, 24, ILI9341_BLACK);
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_GREEN, ILI9341_BLACK);
    tft.setCursor(20, 170);
    tft.print("ON "); tft.print(settings.startPsi, 0); tft.print(" PSI");
    lastDisplayedStartPsi = settings.startPsi;
  }

  if (firstMainDisplay || settings.stopPsi != lastDisplayedStopPsi) {
    tft.fillRect(160, 166, 145, 24, ILI9341_BLACK);
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_YELLOW, ILI9341_BLACK);
    tft.setCursor(165, 170);
    tft.print("OFF "); tft.print(settings.stopPsi, 0); tft.print(" PSI");
    lastDisplayedStopPsi = settings.stopPsi;
  }

  if (firstMainDisplay || settings.alarmPsi != lastDisplayedAlarmPsi) {
    tft.fillRect(18, 194, 170, 25, ILI9341_BLACK);
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_RED, ILI9341_BLACK);
    tft.setCursor(20, 198);
    tft.print("ALARMA "); tft.print(settings.alarmPsi, 0);
    lastDisplayedAlarmPsi = settings.alarmPsi;
  }

  if (firstMainDisplay) {
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_WHITE, ILI9341_BLACK);
    tft.setCursor(205, 198);
    tft.print("ENTER");
    firstMainDisplay = false;
  }
}

void drawSettingsScreen() {
  tft.fillScreen(ILI9341_BLACK);
  tft.fillRect(0, 0, 320, 35, ILI9341_DARKCYAN);
  tft.setTextSize(2);
  tft.setTextColor(ILI9341_WHITE, ILI9341_DARKCYAN);
  tft.setCursor(75, 9);
  tft.print("CONFIGURACION");
}

void drawSettingLine(int y, const char *label, const String &value, bool selected) {
  uint16_t background = selected ? ILI9341_NAVY : ILI9341_BLACK;
  uint16_t foreground = selected ? ILI9341_YELLOW : ILI9341_WHITE;
  tft.fillRoundRect(8, y, 304, 34, 5, background);
  tft.setTextSize(2);
  tft.setTextColor(foreground, background);
  tft.setCursor(16, y + 9); tft.print(label);
  tft.setCursor(205, y + 9); tft.print(value);
}

void updateSettingsScreen() {
  drawSettingLine(43, "ARRANQUE", String(settings.startPsi, 0) + " PSI", selectedParameter == PARAM_START);
  drawSettingLine(81, "PARADA", String(settings.stopPsi, 0) + " PSI", selectedParameter == PARAM_STOP);
  drawSettingLine(119, "ALARMA", String(settings.alarmPsi, 0) + " PSI", selectedParameter == PARAM_ALARM);
  drawSettingLine(157, "REPOSO", String(settings.minimumOffSeconds) + " s", selectedParameter == PARAM_MINIMUM_OFF);
  drawSettingLine(195, "CALIBRAR", String(settings.calibration, 1), selectedParameter == PARAM_CALIBRATION);
}

void incrementParameter() {
  switch (selectedParameter) {
    case PARAM_START:
      if (settings.startPsi < settings.stopPsi - 2.0f) settings.startPsi += 1.0f;
      break;
    case PARAM_STOP:
      if (settings.stopPsi < settings.alarmPsi - 2.0f) settings.stopPsi += 1.0f;
      break;
    case PARAM_ALARM:
      if (settings.alarmPsi < SENSOR_MAX_PSI) settings.alarmPsi += 1.0f;
      break;
    case PARAM_MINIMUM_OFF:
      if (settings.minimumOffSeconds < 300) settings.minimumOffSeconds++;
      break;
    case PARAM_CALIBRATION:
      if (settings.calibration < 20.0f) settings.calibration += 0.1f;
      break;
    default: break;
  }
}

void decrementParameter() {
  switch (selectedParameter) {
    case PARAM_START:
      if (settings.startPsi > 0.0f) settings.startPsi -= 1.0f;
      break;
    case PARAM_STOP:
      if (settings.stopPsi > settings.startPsi + 2.0f) settings.stopPsi -= 1.0f;
      break;
    case PARAM_ALARM:
      if (settings.alarmPsi > settings.stopPsi + 2.0f) settings.alarmPsi -= 1.0f;
      break;
    case PARAM_MINIMUM_OFF:
      if (settings.minimumOffSeconds > 1) settings.minimumOffSeconds--;
      break;
    case PARAM_CALIBRATION:
      if (settings.calibration > -20.0f) settings.calibration -= 0.1f;
      break;
    default: break;
  }
}

void updateJoystick() {
  unsigned long now = millis();

  if (digitalRead(BTN_ENTER) == LOW && now - lastEnterTime > DEBOUNCE_MS) {
    if (screenMode == MODE_MAIN) {
      screenMode = MODE_SETTINGS;
      selectedParameter = PARAM_START;
      setCompressor(false);
      drawSettingsScreen();
      updateSettingsScreen();
    } else {
      saveSettings();
      screenMode = MODE_MAIN;
      compressorOffTime = millis() - (unsigned long)settings.minimumOffSeconds * 1000UL;
      drawMainScreen();
      updatePressureControl();
      updateMainScreen();
    }
    lastEnterTime = now;
  }

  if (screenMode != MODE_SETTINGS) return;

  // RIGHT baja por la lista
  if (digitalRead(BTN_RIGHT) == LOW && now - lastRightTime > DEBOUNCE_MS) {
    int next = (int)selectedParameter + 1;
    if (next >= PARAM_COUNT) next = 0;
    selectedParameter = (Parameter)next;
    updateSettingsScreen();
    lastRightTime = now;
  }

  // LEFT sube por la lista
  if (digitalRead(BTN_LEFT) == LOW && now - lastLeftTime > DEBOUNCE_MS) {
    int previous = (int)selectedParameter - 1;
    if (previous < 0) previous = PARAM_COUNT - 1;
    selectedParameter = (Parameter)previous;
    updateSettingsScreen();
    lastLeftTime = now;
  }

  if (digitalRead(BTN_UP) == LOW && now - lastUpTime > DEBOUNCE_MS) {
    incrementParameter();
    updateSettingsScreen();
    lastUpTime = now;
  }

  if (digitalRead(BTN_DOWN) == LOW && now - lastDownTime > DEBOUNCE_MS) {
    decrementParameter();
    updateSettingsScreen();
    lastDownTime = now;
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(COMPRESSOR_OUT, OUTPUT);
  compressorOn = false;
  digitalWrite(COMPRESSOR_OUT, LOW);

  pinMode(BTN_UP, INPUT_PULLUP);
  pinMode(BTN_DOWN, INPUT_PULLUP);
  pinMode(BTN_LEFT, INPUT_PULLUP);
  pinMode(BTN_RIGHT, INPUT_PULLUP);
  pinMode(BTN_ENTER, INPUT_PULLUP);

  analogReadResolution(12);
  analogSetPinAttenuation(PRESSURE_ADC_PIN, ADC_11db);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(1);

  loadSettings();

  // Permite arranque inmediato al energizar si la presión está por debajo de ARRANQUE.
  compressorOffTime = millis() - (unsigned long)settings.minimumOffSeconds * 1000UL;

  updatePressure();
  updatePressureControl();
  drawMainScreen();
  updateMainScreen();
}

void loop() {
  unsigned long now = millis();
  updateJoystick();

  if (screenMode == MODE_MAIN) {
    if (now - lastSensorTime >= SENSOR_INTERVAL_MS) {
      lastSensorTime = now;
      updatePressure();
      updatePressureControl();
    }

    if (now - lastDisplayTime >= DISPLAY_INTERVAL_MS) {
      lastDisplayTime = now;
      updateMainScreen();
    }
  } else {
    setCompressor(false);
  }
}
