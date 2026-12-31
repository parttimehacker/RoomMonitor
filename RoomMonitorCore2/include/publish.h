// Decides what to send to MQTT and when. No hardware or network code.
#pragma once
#include <cstdio>

#include "rooms.h"

// Each value is sent as plain text to <room topic>/<name>, for example
// diy/upper/bedroom/temperature.
class Publisher {
 public:
  // send(topic, value) is called for each message. `all` resends everything,
  // for use after connecting. `skipRoom` is being calibrated, so its trial
  // temperature is held back (-1 = none).
  template <typename Send>
  void update(const Room* rooms, uint32_t now, bool all, int skipRoom, Send send) {
    for (int i = 0; i < ROOM_COUNT; i++) publishRoom(i, rooms[i], now, all, i == skipRoom, send);
  }

 private:
  struct Sent {
    int online = -1;        // -1 = nothing sent yet
    int motion = -1;
    bool readings = false;
    uint32_t readingsMs = 0;
  };
  Sent sent[ROOM_COUNT];

  template <typename Send>
  void publishRoom(int i, const Room& room, uint32_t now, bool all, bool skip, Send send) {
    Sent& last = sent[i];
    char topic[64], value[16];
    auto put = [&](const char* name, const char* format, auto number) {
      snprintf(topic, sizeof(topic), "%s/%s", ROOMS[i].topic, name);
      snprintf(value, sizeof(value), format, number);
      send(topic, value);
    };

    if (all) last = Sent{};
    // A room not heard since startup gets the same grace as a silent one.
    uint32_t quietMs = room.heard ? now - room.lastHeardMs : now;
    bool online = room.heard && quietMs <= SILENT_AFTER_MS;
    if (!online && quietMs <= SILENT_AFTER_MS) return;

    if (last.online != (online ? 1 : 0)) {
      last.online = online ? 1 : 0;
      put("status", "%s", online ? "online" : "offline");
      last.readings = false;               // send fresh values when it returns
      last.motion = -1;
    }
    if (!online) return;

    if (room.motion != NO_PIR && last.motion != room.motion) {
      last.motion = room.motion;
      put("motion", "%d", (int)room.motion);
    }

    if (skip || (last.readings && now - last.readingsMs < PUBLISH_EVERY_MS)) return;
    last.readings = true;
    last.readingsMs = now;
    put("temperature", "%.1f", room.temperatureF);
    put("humidity", "%.1f", room.humidity);
    put("pressure", "%.1f", room.pressureHpa / 10);      // kPa, like diyha3-sensor
    put("light", "%d", (int)room.light);
    put("sound", "%.1f", room.soundAverage);
    put("soundPeak", "%.1f", room.soundPeak);
    put("vibration", "%.3f", room.vibrationG);
    if (room.batteryV > 0) put("battery", "%.2f", room.batteryV);
  }
};
