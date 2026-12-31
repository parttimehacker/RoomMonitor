// Draws the two screens, 320 x 240.
#pragma once
#include <M5GFX.h>

#include "rooms.h"

namespace ui {

constexpr uint32_t BACKGROUND = 0x000000;
constexpr uint32_t TILE       = 0x182C42;
constexpr uint32_t TILE_ALERT = 0x8E1F1F;
constexpr uint32_t TILE_QUIET = 0x101821;
constexpr uint32_t TEXT       = 0xFFFFFF;
constexpr uint32_t MUTED      = 0xB5C3D6;
constexpr uint32_t WARNING    = 0xFFC247;
constexpr uint32_t MOTION     = 0xFFEB3B;   // yellower than WARNING
constexpr uint32_t LINE       = 0x5CC8FF;
constexpr uint32_t GRID       = 0x39495A;

constexpr int TILE_W = 154, TILE_H = 102;
inline int tileX(int i) { return i % 2 == 0 ? 4 : 162; }
inline int tileY(int i) { return i < 2 ? 30 : 134; }

// Which room is at this point on the dashboard? -1 = none.
inline int tileAt(int x, int y) {
  for (int i = 0; i < ROOM_COUNT; i++) {
    if (x >= tileX(i) && x < tileX(i) + TILE_W &&
        y >= tileY(i) && y < tileY(i) + TILE_H) return i;
  }
  return -1;
}

inline bool isAlert(Status s) {
  return s == Status::TooCold || s == Status::TooHot || s == Status::TooHumid;
}

inline const char* statusText(Status s) {
  switch (s) {
    case Status::TooCold:  return "Too cold";
    case Status::TooHot:   return "Too hot";
    case Status::TooHumid: return "Too humid";
    case Status::Silent:   return "No signal";
    case Status::Waiting:  return "Waiting";
    default:               return "";
  }
}

inline void formatAge(char* out, size_t size, uint32_t ms) {
  uint32_t s = ms / 1000;
  if (s < 60)        snprintf(out, size, "%us", (unsigned)s);
  else if (s < 3600) snprintf(out, size, "%um", (unsigned)(s / 60));
  else               snprintf(out, size, "%uh", (unsigned)(s / 3600));
}

inline void text(lgfx::LovyanGFX& g, const char* s, int x, int y,
                 const lgfx::IFont* font, uint32_t color,
                 lgfx::textdatum_t datum = lgfx::top_left) {
  g.setFont(font);
  g.setTextColor(g.color888(color >> 16, (color >> 8) & 255, color & 255));
  g.setTextDatum(datum);
  g.drawString(s, x, y);
}

inline uint32_t rgb(lgfx::LovyanGFX& g, uint32_t c) {
  return g.color888(c >> 16, (c >> 8) & 255, c & 255);
}

// The large font has no degree sign, so draw one.
inline void temperature(lgfx::LovyanGFX& g, float f, int x, int y, uint32_t color) {
  char s[12];
  snprintf(s, sizeof(s), "%.1f", f);
  text(g, s, x, y, &fonts::FreeSansBold24pt7b, color);
  int right = x + g.textWidth(s);
  g.drawCircle(right + 8, y + 7, 4, rgb(g, color));
  g.drawCircle(right + 8, y + 7, 3, rgb(g, color));
}

// Nearly empty battery, 22 x 11.
inline void lowBatteryIcon(lgfx::LovyanGFX& g, int x, int y) {
  uint32_t color = rgb(g, WARNING);
  g.drawRect(x, y, 20, 11, color);
  g.fillRect(x + 20, y + 3, 2, 5, color);
  g.fillRect(x + 2, y + 2, 4, 7, color);
}

enum class Link { Off, Down, Up };   // the MQTT connection

inline void drawDashboard(lgfx::LovyanGFX& g, const Room* rooms, uint32_t now,
                          Link mqtt = Link::Off) {
  g.fillScreen(rgb(g, BACKGROUND));

  int reporting = 0;
  for (int i = 0; i < ROOM_COUNT; i++) {
    Status s = statusOf(rooms[i], ROOMS[i], now);
    if (s != Status::Waiting && s != Status::Silent) reporting++;
  }
  char s[32];
  text(g, "Room Monitor", 6, 6, &fonts::FreeSansBold9pt7b, TEXT);
  if (mqtt != Link::Off) {
    text(g, "MQTT", 136, 7, &fonts::Font2, mqtt == Link::Up ? MUTED : WARNING);
  }
  snprintf(s, sizeof(s), "%d of %d reporting", reporting, ROOM_COUNT);
  text(g, s, 314, 6, &fonts::FreeSans9pt7b, MUTED, lgfx::top_right);

  for (int i = 0; i < ROOM_COUNT; i++) {
    const Room& room = rooms[i];
    Status status = statusOf(room, ROOMS[i], now);
    bool quiet = status == Status::Waiting || status == Status::Silent;
    int x = tileX(i), y = tileY(i);

    uint32_t fill = isAlert(status) ? TILE_ALERT : quiet ? TILE_QUIET : TILE;
    g.fillRoundRect(x, y, TILE_W, TILE_H, 8, rgb(g, fill));
    if (status == Status::Silent)
      g.drawRoundRect(x, y, TILE_W, TILE_H, 8, rgb(g, WARNING));

    text(g, ROOMS[i].name, x + 9, y + 9, &fonts::FreeSans9pt7b,
         isAlert(status) ? TEXT : MUTED);

    if (status == Status::Waiting) {
      text(g, "Waiting...", x + 9, y + 44, &fonts::FreeSans9pt7b, MUTED);
      continue;
    }

    if (batteryLow(room, ROOMS[i])) lowBatteryIcon(g, x + TILE_W - 31, y + 10);
    temperature(g, room.temperatureF, x + 8, y + 33, quiet ? MUTED : TEXT);

    if (status == Status::Silent) {
      char age[12];
      formatAge(age, sizeof(age), now - room.lastHeardMs);
      snprintf(s, sizeof(s), "No signal %s", age);
      text(g, s, x + 9, y + 79, &fonts::FreeSans9pt7b, WARNING);
    } else {
      snprintf(s, sizeof(s), "%.0f%%", room.humidity);
      text(g, s, x + 9, y + 79, &fonts::FreeSans9pt7b, isAlert(status) ? TEXT : MUTED);
      if (isAlert(status)) {
        text(g, statusText(status), x + TILE_W - 9, y + 79, &fonts::FreeSansBold9pt7b,
             TEXT, lgfx::top_right);
      } else if (room.motion == 1) {
        g.fillRoundRect(x + TILE_W - 82, y + 74, 76, 23, 6, rgb(g, MOTION));
        text(g, "Motion", x + TILE_W - 44, y + 85, &fonts::FreeSansBold9pt7b,
             BACKGROUND, lgfx::middle_center);
      }
    }
  }
}

inline void drawGraph(lgfx::LovyanGFX& g, const Room& room, int x, int y, int w, int h) {
  float low = 1000, high = -1000;
  for (int i = 0; i < room.historyCount; i++) {
    float v = room.historyAt(i);
    if (std::isnan(v)) continue;
    if (v < low) low = v;
    if (v > high) high = v;
  }
  g.drawRect(x, y, w, h, rgb(g, GRID));
  if (room.historyCount < 2 || low > high) {
    text(g, "Graph appears after 10 minutes", x + w / 2, y + h / 2,
         &fonts::Font2, MUTED, lgfx::middle_center);
    return;
  }

  float bottom = low - 1, top = high + 1;
  int lastX = 0, lastY = 0;
  bool joined = false;
  for (int i = 0; i < room.historyCount; i++) {
    float v = room.historyAt(i);
    if (std::isnan(v)) { joined = false; continue; }
    int px = x + 2 + (int)((long)i * (w - 5) / (room.historyCount - 1));
    int py = y + h - 3 - (int)((v - bottom) / (top - bottom) * (h - 5));
    if (joined) {
      g.drawLine(lastX, lastY, px, py, rgb(g, LINE));
      g.drawLine(lastX, lastY + 1, px, py + 1, rgb(g, LINE));
    } else {
      g.fillRect(px, py, 2, 2, rgb(g, LINE));
    }
    lastX = px; lastY = py; joined = true;
  }

  char s[48];
  int minutes = (room.historyCount - 1) * (HISTORY_EVERY_MS / 60000);
  if (minutes < 120) snprintf(s, sizeof(s), "Last %d min", minutes);
  else               snprintf(s, sizeof(s), "Last %d hours", (minutes + 30) / 60);
  text(g, s, x, y - 17, &fonts::Font2, MUTED);
  snprintf(s, sizeof(s), "low %.1f   high %.1f", low, high);
  text(g, s, x + w, y - 17, &fonts::Font2, MUTED, lgfx::top_right);
}

// Replaces the graph while adjusting. The labels line up with the round buttons.
inline void drawAdjust(lgfx::LovyanGFX& g, const Room& room, bool saveFailed) {
  g.fillRect(0, 160, 320, 80, rgb(g, TILE));
  char s[32];
  snprintf(s, sizeof(s), "Offset %+.1f F", room.offsetTenths / 10.0f);
  text(g, s, 160, 167, &fonts::FreeSansBold9pt7b, TEXT, lgfx::top_center);
  text(g, saveFailed ? "Couldn't save. Try again." : "Tap the screen to cancel", 160, 190,
       &fonts::Font2, saveFailed ? WARNING : MUTED, lgfx::top_center);
  text(g, "-", 53, 212, &fonts::FreeSansBold12pt7b, TEXT, lgfx::top_center);
  text(g, "Hold to save", 160, 216, &fonts::FreeSans9pt7b, TEXT, lgfx::top_center);
  text(g, "+", 267, 212, &fonts::FreeSansBold12pt7b, TEXT, lgfx::top_center);
}

inline void drawDetail(lgfx::LovyanGFX& g, const Room& room, const RoomConfig& config,
                       uint32_t now, bool adjusting = false, bool saveFailed = false) {
  Status status = statusOf(room, config, now);
  g.fillScreen(rgb(g, BACKGROUND));
  g.fillRect(0, 0, 320, 28, rgb(g, isAlert(status) ? TILE_ALERT : TILE));
  g.fillTriangle(8, 14, 16, 8, 16, 20, rgb(g, TEXT));
  text(g, config.name, 24, 6, &fonts::FreeSansBold9pt7b, TEXT);

  char s[32];
  if (status == Status::Waiting) {
    text(g, "Nothing heard yet", 160, 110, &fonts::FreeSans9pt7b, TEXT, lgfx::middle_center);
    text(g, "Check the board's power and DIP switch", 160, 134, &fonts::Font2, MUTED,
         lgfx::middle_center);
    return;
  }
  if (status == Status::Ok) {
    char age[12];
    formatAge(age, sizeof(age), now - room.lastHeardMs);
    snprintf(s, sizeof(s), "%s ago", age);
    text(g, s, 312, 6, &fonts::FreeSans9pt7b, MUTED, lgfx::top_right);
  } else {
    text(g, statusText(status), 312, 6, &fonts::FreeSansBold9pt7b,
         status == Status::Silent ? WARNING : TEXT, lgfx::top_right);
  }

  temperature(g, room.temperatureF, 8, 40, status == Status::Silent ? MUTED : TEXT);
  snprintf(s, sizeof(s), "%.0f%% humidity", room.humidity);
  text(g, s, 10, 88, &fonts::FreeSans9pt7b, TEXT);
  snprintf(s, sizeof(s), "%.1f hPa", room.pressureHpa);
  text(g, s, 10, 110, &fonts::FreeSans9pt7b, TEXT);

  if (room.batteryV > 0) {
    bool low = batteryLow(room, config);
    snprintf(s, sizeof(s), low ? "%.2f V low battery" : "%.2f V battery", room.batteryV);
    text(g, s, 10, 132, &fonts::FreeSans9pt7b, low ? WARNING : TEXT);
  }

  int y = 36;
  auto row = [&](const char* label, const char* value, uint32_t color = TEXT) {
    text(g, label, 168, y, &fonts::FreeSans9pt7b, MUTED);
    text(g, value, 312, y, &fonts::FreeSans9pt7b, color, lgfx::top_right);
    y += 17;
  };
  snprintf(s, sizeof(s), "%u", (unsigned)room.light);         row("Light", s);
  snprintf(s, sizeof(s), "%.0f dB", room.soundAverage);       row("Sound", s);
  snprintf(s, sizeof(s), "%.0f dB", room.soundPeak);          row("Loudest", s);
  snprintf(s, sizeof(s), "%.2f g", room.vibrationG);          row("Vibration", s);
  if (room.motion != NO_PIR) {
    bool moving = room.motion == 1 && status != Status::Silent;
    row("Motion", room.motion ? "Yes" : "No", moving ? MOTION : TEXT);
  }
  snprintf(s, sizeof(s), "%d dBm", room.rssi);                row("Signal", s);
  snprintf(s, sizeof(s), "%+.1f F", room.offsetTenths / 10.0f); row("Offset", s);

  if (adjusting) drawAdjust(g, room, saveFailed);
  else drawGraph(g, room, 8, 176, 304, 58);
}

}  // namespace ui
