#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <DHT.h>

// ---------------- Pin Definitions (No Buzzer, No Touch Sensor) ----------------
constexpr uint8_t MOISTURE_PIN = A0;
constexpr uint8_t LDR_PIN      = A1;
constexpr uint8_t DHT_PIN      = 2;

#define DHTTYPE DHT11
DHT dht(DHT_PIN, DHTTYPE);

// Automatically detects HW-061 I2C address and pin mapping
hd44780_I2Cexp lcd;

// ---------------- Thresholds & Calibration ----------------
constexpr int DRY_SOIL_THRESHOLD      = 650;   // Higher raw value = drier soil -> "Add Water"
constexpr int LOW_LIGHT_PCT_THRESHOLD = 35;    // Below this % light -> "I need sun"
constexpr bool HIGHER_LDR_MEANS_DARK  = true;  // Set false if your LDR raw value increases in bright light
constexpr int LDR_RAW_MIN             = 100;
constexpr int LDR_RAW_MAX             = 950;
constexpr float HIGH_TEMP_C           = 32.0;  // High temperature threshold (°C) -> "High Temperature"

// ---------------- Timing & State ----------------
constexpr unsigned long SENSOR_INTERVAL_MS = 2000;
unsigned long lastSensorReadMs = 0;

int rawMoisture      = 0;
int moisturePct      = 0;
int rawLight         = 0;
int lightPct         = 0;
float tempC          = 0.0;
float humidity       = 0.0;
bool sensorDataValid = false;

enum StatusState {
  STATUS_HAPPY = 0,
  STATUS_HIGH_TEMP,
  STATUS_ADD_WATER,
  STATUS_NEED_SUN
};

StatusState currentStatus = STATUS_HAPPY;

// ---------------- Helper Functions ----------------
void printPaddedLine(uint8_t row, const char* text) {
  lcd.setCursor(0, row);
  size_t len = strlen(text);
  for (uint8_t col = 0; col < 16; col++) {
    if (col < len) {
      lcd.print(text[col]);
    } else {
      lcd.print(' ');
    }
  }
}

void readSensors() {
  rawMoisture = analogRead(MOISTURE_PIN);
  rawLight    = analogRead(LDR_PIN);

  int mappedSoil = map(rawMoisture, 1023, 300, 0, 100);
  moisturePct    = constrain(mappedSoil, 0, 100);

  int mappedLight = HIGHER_LDR_MEANS_DARK
                    ? map(rawLight, LDR_RAW_MAX, LDR_RAW_MIN, 0, 100)
                    : map(rawLight, LDR_RAW_MIN, LDR_RAW_MAX, 0, 100);
  lightPct        = constrain(mappedLight, 0, 100);

  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (isnan(t) || isnan(h)) {
    sensorDataValid = false;
    Serial.println(F("Warning: DHT11 read failed. Check D2, 5V, and GND."));
    return;
  }

  tempC = t;
  humidity = h;
  sensorDataValid = true;
}

StatusState evaluateStatus() {
  if (!sensorDataValid) {
    return STATUS_HAPPY;
  }

  if (tempC > HIGH_TEMP_C) {
    return STATUS_HIGH_TEMP;
  }
  if (rawMoisture > DRY_SOIL_THRESHOLD) {
    return STATUS_ADD_WATER;
  }
  if (lightPct < LOW_LIGHT_PCT_THRESHOLD) {
    return STATUS_NEED_SUN;
  }

  // Every condition is fulfilled
  return STATUS_HAPPY;
}

void updateOutputs() {
  currentStatus = evaluateStatus();

  if (!sensorDataValid) {
    printPaddedLine(0, "DHT11 Read Error");
    printPaddedLine(1, "Check D2/5V/GND");
    return;
  }

  // Line 0 (16 chars max): Temp, Humidity, Soil %, Light %
  char line0[17];
  snprintf(line0, sizeof(line0), "T%d H%d S%d L%d",
           static_cast<int>(round(tempC)),
           static_cast<int>(round(humidity)),
           moisturePct,
           lightPct);
  printPaddedLine(0, line0);

  // Line 1: Status message
  const char* statusText = "Happy Plant";
  switch (currentStatus) {
    case STATUS_HIGH_TEMP:
      statusText = "High Temperature";
      break;
    case STATUS_ADD_WATER:
      statusText = "Add Water";
      break;
    case STATUS_NEED_SUN:
      statusText = "I need sun";
      break;
    case STATUS_HAPPY:
    default:
      statusText = "Happy Plant";
      break;
  }
  printPaddedLine(1, statusText);

  // Serial Monitor log
  Serial.print(F("Temp: ")); Serial.print(tempC, 1);
  Serial.print(F("C | Hum: ")); Serial.print(humidity, 0);
  Serial.print(F("% | Soil: ")); Serial.print(moisturePct); Serial.print(F("% (raw ")); Serial.print(rawMoisture); Serial.print(')');
  Serial.print(F(" | Light: ")); Serial.print(lightPct); Serial.print(F("% (raw ")); Serial.print(rawLight); Serial.print(')');
  Serial.print(F(" | LCD: ")); Serial.println(statusText);
}

// ---------------- Arduino Entry Points ----------------
void setup() {
  Serial.begin(9600);
  dht.begin();

  int lcdStatus = lcd.begin(16, 2);
  if (lcdStatus) {
    hd44780::fatalError(lcdStatus);
  }
  lcd.backlight();

  printPaddedLine(0, "Env Guardian");
  printPaddedLine(1, "Happy Plant Ready");
  delay(1200);
  lcd.clear();

  Serial.println(F("=== Smart Plant & Room Environment Guardian Ready ==="));
}

void loop() {
  unsigned long now = millis();

  if (now - lastSensorReadMs >= SENSOR_INTERVAL_MS) {
    lastSensorReadMs = now;
    readSensors();
    updateOutputs();
  }
}
