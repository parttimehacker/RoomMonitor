// Everything you are likely to change is in this file.
#pragma once
#include <cstdint>

struct RoomConfig {
  const char* name;
  const char* topic;   // MQTT location
  float tempOffsetF;   // starting calibration, used until one is saved on the Core2;
                       // negative because the sensor boards warm themselves
  float tooColdF;
  float tooHotF;
  float tooHumid;      // percent
  float lowBattery;    // volts: about 3.5 for one LiPo cell, 7.0 for two
};

// Position in this list = the Nano's DIP switch setting (0 to 3).
constexpr int ROOM_COUNT = 4;
constexpr RoomConfig ROOMS[ROOM_COUNT] = {
    //  name          topic                offset  cold  hot  humid  low battery
    {"Living room", "diy/main/living",     0.0f,   60,   82,   65,   3.5f},
    {"Bedroom",     "diy/upper/bedroom",   0.0f,   58,   80,   65,   3.5f},
    {"Back Door",   "diy/main/outdoor",    0.0f,   32,  100,  101,   3.5f},   // 101 = never too humid
    {"Garage",      "diy/main/garage",     0.0f,   35,  100,   80,   3.5f},
};

// MQTT broker. Wi-Fi details go in secrets.h, which git ignores.
constexpr char MQTT_HOST[] = "alpha.local";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char MQTT_STATUS_TOPIC[] = "diy/roommonitor/status";   // this display itself

// How often each room's readings are sent. Motion and status go out on change.
constexpr uint32_t PUBLISH_EVERY_MS = 60 * 1000;

// 0 = wide, with the three round touch buttons along the bottom.
// 2 = the same, upside down. (1 and 3 are tall, which the layout doesn't fit.)
constexpr int SCREEN_ROTATION = 0;

constexpr uint8_t SCREEN_BRIGHTNESS = 128;   // 1 to 255

// Go completely dark after this long without a touch. 0 = never.
// Touch the screen to wake it. Readings are still collected while dark.
constexpr uint32_t SCREEN_OFF_AFTER_MS = 60 * 1000;

// true = light up when a room gets too hot, cold or humid, or goes silent.
// false = stay dark no matter what.
constexpr bool WAKE_FOR_ALERTS = false;

// A Nano reports every 10 seconds. Call it silent after this long.
constexpr uint32_t SILENT_AFTER_MS = 2 * 60 * 1000;

// Temperature history: one point every 5 minutes, 24 hours in all.
constexpr uint32_t HISTORY_EVERY_MS = 5 * 60 * 1000;
constexpr int HISTORY_POINTS = 288;
