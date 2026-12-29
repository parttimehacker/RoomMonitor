// Room data: decoding broadcasts, alerts and history. No hardware code.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "config.h"

// Must match Payload in RoomSensorNano.ino and RoomSensorFeather.ino
// (little-endian, 23 bytes). Version 2 sensors send the first 21 bytes.
struct __attribute__((packed)) Payload {
  uint8_t magic0, magic1, version, room;
  uint16_t sequence;
  int16_t temperature;     // 0.01 F
  uint16_t humidity;       // 0.01 %
  uint16_t pressure;       // 0.1 hPa
  uint16_t light;
  uint16_t soundAverage;   // 0.1 dB, relative
  uint16_t soundPeak;      // 0.1 dB, relative
  uint16_t vibration;      // 0.001 g
  uint8_t motion;          // 0 no, 1 yes, 255 no PIR fitted
  uint16_t batteryMv;      // 0.001 V, 0 = not measured
};
static_assert(sizeof(Payload) == 23, "Payload must match the sensor sketches");
constexpr size_t V2_SIZE = 21;   // no batteryMv

constexpr uint8_t NO_PIR = 255;

enum class Status { Waiting, Ok, TooCold, TooHot, TooHumid, Silent };

struct Room {
  bool heard = false;
  uint32_t lastHeardMs = 0;
  int rssi = 0;
  float measuredF = 0, measuredHumidity = 0;     // as sent by the sensor
  int offsetTenths = 0;                          // calibration, 0.1 F
  float temperatureF = 0, humidity = 0;          // corrected
  float pressureHpa = 0;
  float soundAverage = 0, soundPeak = 0, vibrationG = 0;
  uint16_t light = 0;
  uint8_t motion = NO_PIR;
  float batteryV = 0;              // 0 = not measured

  float history[HISTORY_POINTS];   // NAN = no data at that time
  int historyCount = 0;
  int historyNext = 0;

  // i = 0 is the oldest point.
  float historyAt(int i) const {
    int start = (historyNext - historyCount + HISTORY_POINTS) % HISTORY_POINTS;
    return history[(start + i) % HISTORY_POINTS];
  }
  void addHistory(float value) {
    history[historyNext] = value;
    historyNext = (historyNext + 1) % HISTORY_POINTS;
    if (historyCount < HISTORY_POINTS) historyCount++;
  }
};

// Relative humidity reads low when the sensor is warmer than the room.
inline float correctHumidity(float humidity, float measuredF, float actualF) {
  auto saturation = [](float f) {   // Magnus formula
    float c = (f - 32) * 5 / 9;
    return expf(17.62f * c / (243.12f + c));
  };
  float corrected = humidity * saturation(measuredF) / saturation(actualF);
  return corrected > 100 ? 100 : corrected;
}

// ---- Calibration, in tenths of a degree F ----

constexpr int OFFSET_LIMIT = 200;   // 20 F either way
constexpr int OFFSET_STEP = 5;

inline int defaultOffset(int room) { return (int)lroundf(ROOMS[room].tempOffsetF * 10); }

inline void setOffset(Room& room, int tenths) {
  room.offsetTenths = tenths;
  room.temperatureF = room.measuredF + tenths / 10.0f;
  room.humidity = correctHumidity(room.measuredHumidity, room.measuredF, room.temperatureF);
}

// One step up (+1) or down (-1). Stops at the config.h value on the way past,
// so it can always be reached.
inline int stepOffset(int tenths, int direction, int defaultTenths) {
  int next = tenths + direction * OFFSET_STEP;
  if ((tenths < defaultTenths && next > defaultTenths) ||
      (tenths > defaultTenths && next < defaultTenths)) next = defaultTenths;
  if (next > OFFSET_LIMIT) next = OFFSET_LIMIT;
  if (next < -OFFSET_LIMIT) next = -OFFSET_LIMIT;
  return next;
}

// `data` is the advertisement's manufacturer data, company ID included.
inline bool decode(const uint8_t* data, size_t length, Payload& out) {
  if (length != 2 + sizeof(Payload) && length != 2 + V2_SIZE) return false;
  if (data[0] != 0xFF || data[1] != 0xFF) return false;
  size_t size = length - 2;
  out = Payload{};               // batteryMv stays 0 for version 2
  memcpy(&out, data + 2, size);
  return out.magic0 == 'R' && out.magic1 == 'S' &&
         out.version == (size == V2_SIZE ? 2 : 3) &&
         out.room < ROOM_COUNT;
}

inline void updateRoom(Room& room, const Payload& p, int rssi, uint32_t now) {
  room.measuredF = p.temperature / 100.0f;
  room.measuredHumidity = p.humidity / 100.0f;
  setOffset(room, room.offsetTenths);
  room.pressureHpa = p.pressure / 10.0f;
  room.light = p.light;
  room.soundAverage = p.soundAverage / 10.0f;
  room.soundPeak = p.soundPeak / 10.0f;
  room.vibrationG = p.vibration / 1000.0f;
  room.motion = p.motion;
  room.batteryV = p.batteryMv / 1000.0f;
  room.rssi = rssi;
  room.lastHeardMs = now;
  room.heard = true;
}

inline Status statusOf(const Room& room, const RoomConfig& config, uint32_t now) {
  if (!room.heard) return Status::Waiting;
  if (now - room.lastHeardMs > SILENT_AFTER_MS) return Status::Silent;
  if (room.temperatureF < config.tooColdF) return Status::TooCold;
  if (room.temperatureF > config.tooHotF) return Status::TooHot;
  if (room.humidity > config.tooHumid) return Status::TooHumid;
  return Status::Ok;
}

inline bool batteryLow(const Room& room, const RoomConfig& config) {
  return room.batteryV > 0 && room.batteryV < config.lowBattery;
}

// Call every HISTORY_EVERY_MS. Gaps are recorded so the graph shows them.
inline void recordHistory(Room& room, const RoomConfig& config, uint32_t now) {
  Status s = statusOf(room, config, now);
  if (s == Status::Waiting) return;
  room.addHistory(s == Status::Silent ? NAN : room.temperatureF);
}
