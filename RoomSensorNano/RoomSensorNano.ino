// RoomSensorNano - broadcasts room conditions over Bluetooth LE.
// Board:     Arduino Nano 33 BLE Sense (Rev1)
// Libraries: ArduinoBLE, Arduino_HTS221, Arduino_LPS22HB,
//            Arduino_APDS9960, Arduino_LSM9DS1
//            (PDM, for the microphone, comes with the board package)
//
// The room number (0-3) comes from a 2-position DIP switch, so every
// board runs this same sketch. Wire each switch between its pin and GND.
// ON = 1. No resistors needed.
//
// Nothing connects to this board. Readings travel inside its
// advertisements, so one M5Stack Core2 can hear many rooms.
// The microphone is used only to measure loudness. No audio is
// stored or sent.

#include <ArduinoBLE.h>
#include <Arduino_HTS221.h>
#include <Arduino_LPS22HB.h>
#include <Arduino_APDS9960.h>
#include <Arduino_LSM9DS1.h>
#include <PDM.h>

const int DIP_PIN_1 = 3;              // switch 1, worth 1
const int DIP_PIN_2 = 4;              // switch 2, worth 2
const int PIR_PIN = -1;               // set to 2 if you add PIR motion sensors

// Battery voltage. This board can't measure it without two added resistors:
//   battery + --- R_TOP --- A0 --- R_BOTTOM --- GND
// Then set BATTERY_PIN to A0. Leave at -1 if not wired.
// A0 must never see more than 3.3 V, so pick resistors for your battery:
//   up to 5 V (one LiPo cell):   100 and 100
//   up to 9 V (two LiPo cells):  220 and 100
const int BATTERY_PIN = -1;
const uint32_t R_TOP_K = 100;         // in thousands of ohms
const uint32_t R_BOTTOM_K = 100;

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
  uint16_t light;         // raw sensor counts, not lux
  uint16_t soundAverage;  // 0.1 dB, relative (not calibrated)
  uint16_t soundPeak;     // 0.1 dB, loudest 1/60 second or so
  uint16_t vibration;     // 0.001 g, strongest movement of the board
  uint8_t  motion;        // PIR: 0 no, 1 yes, 255 not fitted
  uint16_t batteryMv;     // 0.001 V, 0 = not measured
};

// Global on purpose: ArduinoBLE keeps a pointer to this data.
Payload payload = {'R', 'S', 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, NO_PIR, 0};

void fail(const char* message) {
  while (true) {
    Serial.println(message);
    digitalWrite(LED_BUILTIN, HIGH);
    delay(200);
    digitalWrite(LED_BUILTIN, LOW);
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

void collectSound() {
  noInterrupts();
  float sum = energySum;
  float peak = energyPeak;
  uint32_t count = blockCount;
  energySum = 0;
  energyPeak = 0;
  blockCount = 0;
  interrupts();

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

  if (!IMU.accelerationAvailable()) return;
  float x, y, z;
  IMU.readAcceleration(x, y, z);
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
  payload.vibration = (uint16_t)lround(min(vibrationPeak, 60.0f) * 1000);
  vibrationPeak = 0;
  payload.motion = PIR_PIN < 0 ? NO_PIR : (motionSeen ? 1 : 0);
  motionSeen = false;
}

// ---- Everything else -------------------------------------------------

uint16_t readLight() {
  unsigned long start = millis();
  while (!APDS.colorAvailable()) {
    if (millis() - start > 500) return payload.light;   // keep last value
    delay(5);
  }
  int r, g, b, clear;
  APDS.readColor(r, g, b, clear);
  return (uint16_t)constrain(clear, 0, 65535);
}

uint16_t readBatteryMv() {
  if (BATTERY_PIN < 0) return 0;
  analogReadResolution(12);             // full scale is the board's 3.3 V
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(BATTERY_PIN);
  uint32_t pinMv = sum * 3300 / (8 * 4096);
  return pinMv * (R_TOP_K + R_BOTTOM_K) / R_BOTTOM_K;
}

void updateReadings() {
  float temperature = HTS.readTemperature(FAHRENHEIT);
  float humidity = HTS.readHumidity();
  float pressure = BARO.readPressure() * 10.0f;         // kPa to hPa

  payload.room = readRoom();            // switch changes apply within 10 s
  payload.sequence++;
  payload.temperature = (int16_t)lround(temperature * 100);
  payload.humidity = (uint16_t)lround(constrain(humidity, 0.0f, 100.0f) * 100);
  payload.pressure = (uint16_t)lround(pressure * 10);
  payload.light = readLight();
  collectSound();
  collectMovement();
  payload.batteryMv = readBatteryMv();

  BLE.stopAdvertise();
  BLE.setManufacturerData(COMPANY_ID, (const uint8_t*)&payload, sizeof(payload));
  BLE.advertise();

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

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(DIP_PIN_1, INPUT_PULLUP);
  pinMode(DIP_PIN_2, INPUT_PULLUP);
  if (PIR_PIN >= 0) pinMode(PIR_PIN, INPUT);

  if (!HTS.begin())  fail("Temperature/humidity sensor failed");
  if (!BARO.begin()) fail("Pressure sensor failed");
  if (!APDS.begin()) fail("Light sensor failed");
  if (!IMU.begin())  fail("Motion sensor failed");
  if (!BLE.begin())  fail("Bluetooth failed");

  PDM.onReceive(onAudio);
  if (!PDM.begin(1, 16000)) fail("Microphone failed");

  BLE.setConnectable(false);
  BLE.setAdvertisingInterval(800);    // 800 x 0.625 ms = twice a second
  lastUpdate = millis();              // first report after 10 s of listening
}

void loop() {
  BLE.poll();
  sampleMovement();
  if (millis() - lastUpdate >= UPDATE_MS) {
    lastUpdate = millis();
    updateReadings();
  }
}
