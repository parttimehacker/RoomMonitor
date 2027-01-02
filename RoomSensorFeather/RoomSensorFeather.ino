// RoomSensorFeather - RoomSensor for the Adafruit Feather nRF52840 Sense.
// Broadcasts room conditions over Bluetooth LE in the same format as the
// Arduino Nano version, so the M5Stack Core2 can hear both.
//
// Board:     Adafruit Feather nRF52840 Sense ("Adafruit nRF52" package)
// Libraries: Adafruit APDS9960, Adafruit BMP280, Adafruit SHT31,
//            Adafruit LSM6DS, Adafruit NeoPixel, Adafruit SSD1306
//            (accept their dependencies)
//            Bluetooth and microphone support come with the board package.
//
// The plain Feather nRF52840 Express has no sensors and won't work.
//
// The room number (0-3) comes from a 2-position DIP switch.
// Wire switch 1 between pin 5 and GND, and switch 2 between pin 6 and GND.
// ON = 1. No resistors needed. (Pins 3 and 4, used on the Nano, are taken
// on this board.)
//
// An SSD1306 display is optional: SDA to SDA, SCL to SCL, power to 3V3.
//
// The microphone is used only to measure loudness. No audio is
// stored or sent.

#include <Adafruit_TinyUSB.h>         // for Serial
#include <Adafruit_APDS9960.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_LSM6DS33.h>
#include <Adafruit_LSM6DS3TRC.h>
#include <Adafruit_NeoPixel.h>
#include <Adafruit_SHT31.h>
#include <PDM.h>
#include <bluefruit.h>

#include "board_status.h"

const int DIP_PIN_1 = 5;              // switch 1, worth 1
const int DIP_PIN_2 = 6;              // switch 2, worth 2
const int PIR_PIN = 9;               // set to 9 if you add a PIR motion sensor

// Set to PIN_VBAT when a LiPo is plugged into the battery connector. The board
// has the wiring built in. Leave at -1 with no battery: the reading would be
// meaningless. While on USB power it shows the charging voltage.
const int BATTERY_PIN = PIN_VBAT;

// Corrects this board's light reading, so boards in the same light agree.
// See "Light calibration" in the README. 1.0 = no correction.
const float LIGHT_SCALE = 1.0;

const char VERSION[] = "1.4";         // change this when you change the sketch

// The optional SSD1306 display turns off after this long, to save power and
// wear. Press reset, or change the room, to see it again. 0 = always on.
// It stays on while anything is wrong.
const unsigned long DISPLAY_OFF_AFTER_MS = 5 * 60 * 1000UL;

const unsigned long UPDATE_MS = 10000;
const uint16_t COMPANY_ID = 0xFFFF;   // reserved for testing, not for products
const uint8_t NO_PIR = 255;

// Must match Payload in rooms.h of RoomMonitorCore2 (little-endian, 23 bytes).
// Bluetooth leaves room for 24 bytes at most.
struct __attribute__((packed)) Payload {
  uint8_t  magic0;
  uint8_t  magic1;
  uint8_t  version;
  uint8_t  room;
  uint16_t sequence;
  int16_t  temperature;   // 0.01 F
  uint16_t humidity;      // 0.01 %
  uint16_t pressure;      // 0.1 hPa
  uint16_t light;         // sensor counts, not lux
  uint16_t soundAverage;  // 0.1 dB, relative (not calibrated)
  uint16_t soundPeak;     // 0.1 dB, loudest 1/60 second or so
  uint16_t vibration;     // 0.001 g, strongest movement of the board
  uint8_t  motion;        // PIR: 0 no, 1 yes, 255 not fitted
  uint16_t batteryMv;     // 0.001 V, 0 = not measured
};

Payload payload = {'R', 'S', 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, NO_PIR, 0};

Adafruit_SHT31 sht;                   // temperature and humidity
Adafruit_BMP280 bmp;                  // pressure
Adafruit_APDS9960 apds;               // light
Adafruit_LSM6DS33 imuOld;             // boards made before 2024
Adafruit_LSM6DS3TRC imuNew;           // boards made since
Adafruit_LSM6DS* imu = nullptr;       // whichever one is fitted
Adafruit_NeoPixel pixel(1, PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);

// ---- Identification and status ---------------------------------------

BoardStatus board;
bool broadcasting = false;

const SensorCheck SENSORS[] = {
  {"Temp", 0x44}, {"Press", 0x77}, {"Light", 0x39}, {"Move", 0x6A},
};

// The sensors and the display share one I2C bus on this board.
bool sensorAnswers(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

const char* restartReason() {
  uint32_t reason = readResetReason();
  if (reason & POWER_RESETREAS_RESETPIN_Msk) return "Reset button";
  if (reason & POWER_RESETREAS_DOG_Msk)      return "Watchdog";
  if (reason & POWER_RESETREAS_LOCKUP_Msk)   return "Crash";
  if (reason & POWER_RESETREAS_SREQ_Msk)     return "Upload/restart";
  return "Power on";
}

void fail(const char* message) {
  board.showFailure(message);
  while (true) {
    Serial.println(message);
    digitalWrite(LED_RED, HIGH);
    delay(200);
    digitalWrite(LED_RED, LOW);
    delay(200);
  }
}

// An ON switch connects its pin to GND, so ON reads LOW.
uint8_t readRoom() {
  uint8_t room = 0;
  if (digitalRead(DIP_PIN_1) == LOW) room += 1;
  if (digitalRead(DIP_PIN_2) == LOW) room += 2;
  return room;
}

// ---- Sound -----------------------------------------------------------

int16_t samples[256];
volatile float energySum = 0;
volatile float energyPeak = 0;
volatile uint32_t blockCount = 0;
volatile int blocksToSkip = 60;       // ignore the microphone's startup noise

// Called by the PDM library whenever a block of audio is ready.
void onAudio() {
  int bytes = PDM.available();
  if (bytes > (int)sizeof(samples)) bytes = sizeof(samples);
  int count = PDM.read(samples, bytes) / 2;
  if (count <= 0) return;
  if (blocksToSkip > 0) {
    blocksToSkip = blocksToSkip - 1;
    return;
  }

  int32_t sum = 0;
  int64_t sumSquares = 0;
  for (int i = 0; i < count; i++) {
    sum += samples[i];
    sumSquares += (int32_t)samples[i] * samples[i];
  }
  float mean = (float)sum / count;
  float energy = (float)sumSquares / count - mean * mean;

  energySum = energySum + energy;
  if (energy > energyPeak) energyPeak = energy;
  blockCount = blockCount + 1;
}

uint16_t toDecibels10(float energy) {
  if (energy < 1.0f) return 0;
  return (uint16_t)lround(100.0f * log10f(energy));   // 10 log10, in 0.1 dB
}

bool microphoneWorking = false;

void collectSound() {
  NVIC_DisableIRQ(PDM_IRQn);          // pause only the microphone interrupt
  float sum = energySum;
  float peak = energyPeak;
  uint32_t count = blockCount;
  energySum = 0;
  energyPeak = 0;
  blockCount = 0;
  NVIC_EnableIRQ(PDM_IRQn);

  microphoneWorking = count > 0;
  if (count == 0) return;             // keep the last values
  payload.soundAverage = toDecibels10(sum / count);
  payload.soundPeak = toDecibels10(peak);
}

// ---- Vibration and motion --------------------------------------------

float restX, restY, restZ;            // slowly follows the resting position
bool haveRest = false;
float vibrationPeak = 0;
bool motionSeen = false;

void sampleMovement() {
  if (PIR_PIN >= 0 && digitalRead(PIR_PIN) == HIGH) motionSeen = true;

  float x, y, z;                      // in g
  if (!imu->accelerationAvailable() || !imu->readAcceleration(x, y, z)) return;
  if (!haveRest) {
    restX = x; restY = y; restZ = z;
    haveRest = true;
    return;
  }
  float dx = x - restX, dy = y - restY, dz = z - restZ;
  float change = sqrtf(dx * dx + dy * dy + dz * dz);
  if (change > vibrationPeak) vibrationPeak = change;
  restX += 0.05f * dx;
  restY += 0.05f * dy;
  restZ += 0.05f * dz;
}

void collectMovement() {
  payload.vibration = (uint16_t)lroundf(fminf(vibrationPeak, 60.0f) * 1000);
  vibrationPeak = 0;
  payload.motion = PIR_PIN < 0 ? NO_PIR : (motionSeen ? 1 : 0);
  motionSeen = false;
}

// ---- Everything else -------------------------------------------------

uint16_t scaleLight(long count) {
  return (uint16_t)constrain(lroundf(count * LIGHT_SCALE), 0L, 65535L);
}

uint16_t readLight() {
  if (!apds.colorDataReady()) return payload.light;     // keep last value
  uint16_t r, g, b, clear;
  apds.getColorData(&r, &g, &b, &clear);
  return scaleLight(clear);
}

uint16_t readBatteryMv() {
  if (BATTERY_PIN < 0) return 0;
  analogReference(AR_INTERNAL_3_0);     // full scale is 3.0 V
  analogReadResolution(12);
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(BATTERY_PIN);
  return sum * 3000 / (8 * 4096) * 2;   // the board halves the voltage
}

void broadcast() {
  uint8_t data[2 + sizeof(Payload)];
  data[0] = COMPANY_ID & 0xFF;
  data[1] = COMPANY_ID >> 8;
  memcpy(data + 2, &payload, sizeof(payload));

  if (Bluefruit.Advertising.isRunning()) Bluefruit.Advertising.stop();
  Bluefruit.Advertising.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAG_LE_GENERAL_DISC_MODE |
                                 BLE_GAP_ADV_FLAG_BR_EDR_NOT_SUPPORTED);
  Bluefruit.Advertising.addManufacturerData(data, sizeof(data));
  broadcasting = Bluefruit.Advertising.start(0);
  if (!broadcasting) Serial.println("Broadcast failed");
}

void updateReadings() {
  float celsius, humidity;
  float pressure = bmp.readPressure() / 100.0f;         // Pa to hPa
  if (!sht.readBoth(&celsius, &humidity) || isnan(celsius) || isnan(humidity) ||
      isnan(pressure)) {
    // Go quiet instead of repeating old numbers. The Core2 will show
    // "No signal" if this lasts more than 2 minutes.
    Serial.println("Sensor read failed");
    if (Bluefruit.Advertising.isRunning()) Bluefruit.Advertising.stop();
    broadcasting = false;
    return;
  }
  float temperature = celsius * 9 / 5 + 32;

  payload.room = readRoom();            // switch changes apply within 10 s
  payload.sequence++;
  payload.temperature = (int16_t)lroundf(temperature * 100);
  payload.humidity = (uint16_t)lroundf(constrain(humidity, 0.0f, 100.0f) * 100);
  payload.pressure = (uint16_t)lroundf(pressure * 10);
  payload.light = readLight();
  collectSound();
  collectMovement();
  payload.batteryMv = readBatteryMv();
  broadcast();

  Serial.print("room ");        Serial.print(payload.room);
  Serial.print("  temp F ");    Serial.print(temperature, 1);
  Serial.print("  humidity ");  Serial.print(humidity, 1);
  Serial.print("  hPa ");       Serial.print(pressure, 1);
  Serial.print("  light ");     Serial.print(payload.light);
  Serial.print("  sound avg "); Serial.print(payload.soundAverage / 10.0f, 1);
  Serial.print(" peak ");       Serial.print(payload.soundPeak / 10.0f, 1);
  Serial.print("  vibration g "); Serial.print(payload.vibration / 1000.0f, 3);
  Serial.print("  motion ");
  Serial.print(payload.motion == NO_PIR ? "n/a" : payload.motion ? "yes" : "no");
  Serial.print("  battery ");
  if (payload.batteryMv == 0) Serial.println("n/a");
  else { Serial.print(payload.batteryMv / 1000.0f, 2); Serial.println(" V"); }
}

unsigned long lastUpdate = 0;

void updateStatus() {
  BoardState state = {};
  state.room = readRoom();
  state.broadcasting = broadcasting;
  state.microphone = microphoneWorking;
  state.pirFitted = PIR_PIN >= 0;
  state.motion = payload.motion == 1;
  state.sent = payload.sequence;
  state.batteryMv = payload.batteryMv;
  board.update(state);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_RED, OUTPUT);
  digitalWrite(LED_RED, LOW);
  pixel.begin();
  pixel.clear();
  pixel.show();                       // NeoPixel off

  pinMode(DIP_PIN_1, INPUT_PULLUP);
  pinMode(DIP_PIN_2, INPUT_PULLUP);
  if (PIR_PIN >= 0) pinMode(PIR_PIN, INPUT);

  board.begin({"Feather nRF52840 Sense", "Feather Sense", VERSION, __DATE__, restartReason(),
               SENSORS, 4, sensorAnswers, DISPLAY_OFF_AFTER_MS, (uint32_t)dbgHeapTotal(),
               readCPUTemperature}, readRoom());

  if (!sht.begin())  fail("Temperature and humidity sensor failed");
  if (!bmp.begin())  fail("Pressure sensor failed");
  if (!apds.begin()) fail("Light sensor failed");
  apds.setADCGain(APDS9960_AGAIN_4X);  // the same settings as the Nano, which
  apds.setADCIntegrationTime(100);      // allow counts up to 36900
  apds.enableColor(true);

  if (imuNew.begin_I2C())      imu = &imuNew;
  else if (imuOld.begin_I2C()) imu = &imuOld;
  else fail("Motion sensor failed");
  imu->setAccelRange(LSM6DS_ACCEL_RANGE_4_G);           // readAcceleration needs 4 g
  imu->setAccelDataRate(LSM6DS_RATE_104_HZ);

  Bluefruit.autoConnLed(false);       // blue LED off
  if (!Bluefruit.begin()) fail("Bluetooth failed");
  Bluefruit.setTxPower(4);
  Bluefruit.Advertising.setType(BLE_GAP_ADV_TYPE_NONCONNECTABLE_NONSCANNABLE_UNDIRECTED);
  Bluefruit.Advertising.setInterval(800, 800);          // 800 x 0.625 ms = twice a second
  Bluefruit.Advertising.setFastTimeout(0);              // never change speed

  PDM.onReceive(onAudio);
  if (!PDM.begin(1, 16000)) fail("Microphone failed");

  lastUpdate = millis();              // first report after 10 s of listening
}

void loop() {
  sampleMovement();
  if (millis() - lastUpdate >= UPDATE_MS) {
    lastUpdate = millis();
    updateReadings();
    updateStatus();
  }
  board.run();
  delay(5);                           // lets the chip rest, so it runs cooler
}
