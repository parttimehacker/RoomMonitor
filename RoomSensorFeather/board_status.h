// Board identification and status, for the Serial Monitor and an optional
// 128 x 64 SSD1306 OLED on I2C. None of this is broadcast.
//
// This file is the same in RoomSensorNano and RoomSensorFeather. If you change
// one, copy it to the other.
#pragma once
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Wire.h>
#include <malloc.h>

const unsigned long PAGE_MS = 4000;   // time for each page
const uint32_t MEMORY_BYTES = 256 * 1024UL;   // both boards use the nRF52840

struct SensorCheck {
  const char* name;                   // up to 6 letters
  uint8_t address;                    // on the sensor I2C bus
};

// What the sketch tells this file about itself, once.
struct BoardInfo {
  const char* model;
  const char* shortModel;             // for the display, up to 13 letters
  const char* version;
  const char* built;
  const char* restart;                // why the board last started
  const SensorCheck* sensors;
  int sensorCount;
  bool (*answers)(uint8_t address);   // is this sensor responding?
  unsigned long displayOffAfterMs;    // 0 = never
  uint32_t heapBytes;                 // memory the sketch can hand out as it runs
  float (*chipCelsius)();             // the processor's own thermometer
};

// What changes, filled in after each set of readings.
struct BoardState {
  uint8_t room;
  bool broadcasting;
  bool microphone;
  bool pirFitted;
  bool motion;
  uint16_t sent;
  uint16_t batteryMv;                 // 0 = not measured
};

class BoardStatus {
 public:
  void begin(const BoardInfo& boardInfo, uint8_t room) {
    info = boardInfo;
    lowestFree = freeMemory();
    state.room = room;
    snprintf(id, sizeof(id), "%08lX%08lX", (unsigned long)NRF_FICR->DEVICEID[1],
             (unsigned long)NRF_FICR->DEVICEID[0]);
    Wire.begin();
    findDisplay();
    wake();
    draw();
  }

  // Call after each set of readings.
  void update(const BoardState& newState) {
    if (newState.room != state.room) wake();
    if (newState.broadcasting && newState.sent != state.sent) sentAt = millis();
    state = newState;
    haveState = true;
    allWell = true;
    if (!state.broadcasting) countError("send");
    if (!state.microphone) countError("Mic");
    for (int i = 0; i < info.sensorCount && i < MAX_SENSORS; i++) {
      working[i] = info.answers(info.sensors[i].address);
      if (!working[i]) countError(info.sensors[i].name);
    }
    if (!allWell) wake();             // stay on while something is wrong
    lowestFree = min(lowestFree, freeMemory());
    findDisplay();
    printStatus();
  }

  // Call from loop().
  void run() {
    unsigned long now = millis();
    upMs += (uint32_t)(now - lastRun);   // keeps counting when millis() starts over
    lastRun = now;

    // Print the identification each time the Serial Monitor is opened.
    bool open = (bool)Serial;
    if (open && !serialOpen) printIdentity();
    serialOpen = open;

    if (!displayAddress || !displayOn) return;
    if (info.displayOffAfterMs > 0 && now - wokeAt >= info.displayOffAfterMs) {
      displayOn = false;
      oled.ssd1306_command(SSD1306_DISPLAYOFF);
    } else if (now - pageAt >= PAGE_MS) {
      pageAt = now;
      page = haveState ? (page + 1) % PAGES : 0;
      draw();
    } else if (page == HEALTH && now - drawnAt >= 1000) {
      draw();                         // keep the seconds counting
    }
  }

  // Something failed at startup, so the sketch can't go on.
  void showFailure(const char* message) {
    if (!displayAddress) return;
    title("FAILED");
    // Start a new line wherever the next word won't fit.
    char word[24];
    int number = 0;
    line(0);
    while (*message) {
      size_t length = strcspn(message, " ");
      snprintf(word, sizeof(word), "%.*s", (int)length, message);
      if (oled.getCursorX() > 0 && oled.getCursorX() + width(word) > 128) line(++number);
      oled.print(word);
      oled.print(" ");
      message += length + strspn(message + length, " ");
    }
    oled.display();
  }

  void printIdentity() {
    Serial.println();
    Serial.print("board         "); Serial.println(info.model);
    Serial.print("id            "); Serial.println(id);
    Serial.print("version       "); Serial.print(info.version);
    Serial.print(", built ");       Serial.println(info.built);
    Serial.print("room          "); Serial.println(state.room);
    Serial.print("last restart  "); Serial.println(info.restart);
    Serial.print("display       ");
    if (displayAddress) { Serial.print("found at 0x"); Serial.println(displayAddress, HEX); }
    else Serial.println("none");
    Serial.println();
  }

 private:
  static const int PAGES = 6;
  static const int HEALTH = 5;
  static const int MAX_SENSORS = 6;

  Adafruit_SSD1306 oled{128, 64, &Wire, -1, 400000, 100000};
  BoardInfo info = {};
  BoardState state = {};
  char id[17] = "";
  bool working[MAX_SENSORS] = {};
  bool haveState = false, allWell = true, serialOpen = false;
  uint8_t displayAddress = 0;         // 0 = no display
  bool displayOn = false;
  int page = 0;
  unsigned long pageAt = 0, drawnAt = 0, wokeAt = 0, lastRun = 0, sentAt = 0;
  uint32_t errors = 0;                // failed checks since startup
  const char* lastError = "";
  uint64_t upMs = 0;
  uint32_t lowestFree = 0;

  // Memory not in use right now. Everything else counts as used, including
  // what Bluetooth and the board's own software set aside.
  uint32_t freeMemory() { return info.heapBytes - mallinfo().uordblks; }

  void countError(const char* name) {
    allWell = false;
    errors++;
    lastError = name;
  }

  float chipFahrenheit() { return info.chipCelsius() * 9 / 5 + 32; }

  static bool displayAnswers(uint8_t address) {
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
  }

  // These displays come set to one of two addresses. Looking again after each
  // update also recovers from a loose wire.
  void findDisplay() {
    if (displayAddress && displayAnswers(displayAddress)) return;
    displayAddress = displayAnswers(0x3C) ? 0x3C : displayAnswers(0x3D) ? 0x3D : 0;
    if (!displayAddress) return;
    if (!oled.begin(SSD1306_SWITCHCAPVCC, displayAddress, false, false)) {
      displayAddress = 0;
      return;
    }
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextWrap(false);
    oled.clearDisplay();
    oled.display();
    displayOn = true;
    wokeAt = millis();
  }

  void wake() {
    wokeAt = millis();
    if (!displayAddress || displayOn) return;
    displayOn = true;
    oled.ssd1306_command(SSD1306_DISPLAYON);
  }

  // The top 16 rows, which are yellow on some displays.
  void title(const char* text) {
    oled.clearDisplay();
    oled.setFont();
    oled.setTextSize(2);
    oled.setCursor(0, 0);
    oled.print(text);
    oled.setTextSize(1);
    oled.setFont(&FreeSans9pt7b);
  }

  // Three lines of larger text, about 13 letters each.
  void line(int number) { oled.setCursor(0, 30 + number * 15); }

  int width(const char* text) {
    int16_t x, y;
    uint16_t w, h;
    oled.getTextBounds(text, 0, 30, &x, &y, &w, &h);
    return w;
  }

  static uint32_t toKB(uint32_t bytes) { return (bytes + 512) / 1024; }

  void drawMemory(int number, const char* name, uint32_t bytes) {
    line(number);
    oled.print(name);
    oled.setCursor(66, 30 + number * 15);
    oled.print(toKB(bytes));
    oled.print(" KB");
  }

  void printUptime(Print& out) {
    unsigned long minutes = upMs / 60000;
    char text[20];
    snprintf(text, sizeof(text), "%lud %02lu:%02lu", minutes / 1440, minutes / 60 % 24, minutes % 60);
    out.print(text);
  }

  // A name with a tick or a cross. Two fit side by side.
  void drawCheck(int cell, const char* name, bool ok) {
    int x = cell % 2 * 66, y = 30 + cell / 2 * 15;
    for (int i = 0; i < 2; i++) {     // two strokes, so it is thick enough to see
      if (ok) {
        oled.drawLine(x + i, y - 5, x + 3 + i, y - 2, SSD1306_WHITE);
        oled.drawLine(x + 3 + i, y - 2, x + 9 + i, y - 10, SSD1306_WHITE);
      } else {
        oled.drawLine(x + i, y - 10, x + 8 + i, y - 2, SSD1306_WHITE);
        oled.drawLine(x + 8 + i, y - 10, x + i, y - 2, SSD1306_WHITE);
      }
    }
    oled.setCursor(x + 14, y);
    oled.print(name);
  }

  void draw() {
    if (!displayAddress) return;
    drawnAt = millis();
    if (page == 0) {
      char text[12];
      snprintf(text, sizeof(text), "Room %d", state.room);
      title(text);
      line(0); oled.print(info.shortModel);
      line(1); oled.print("Version "); oled.print(info.version);
      line(2); oled.print(info.built);
    } else if (page == 1) {
      title("Board ID");
      line(0); for (int i = 0; i < 8; i++) oled.print(id[i]);
      line(1); oled.print(id + 8);
      line(2); oled.print(info.restart);
    } else if (page == 2) {
      title("Status");
      line(0); oled.print("Up "); printUptime(oled);
      line(1); oled.print(!state.broadcasting ? "Not sending" : allWell ? "Sending, OK" : "Sensor fault");
      line(2);
      if (state.batteryMv == 0) oled.print("No battery");
      else { oled.print("Battery "); oled.print(state.batteryMv / 1000.0f, 2); oled.print(" V"); }
    } else if (page == 3) {
      title("Memory");
      uint32_t free = freeMemory();
      drawMemory(0, "Used", MEMORY_BYTES - free);
      drawMemory(1, "Free", free);
      drawMemory(2, "Lowest", lowestFree);
    } else if (page == 4) {
      title("Sensors");
      int cell = 0;
      for (; cell < info.sensorCount && cell < 4; cell++) {
        drawCheck(cell, info.sensors[cell].name, working[cell]);
      }
      drawCheck(cell, "Mic", state.microphone);
      oled.setCursor(66, 60);
      oled.print(!state.pirFitted ? "No PIR" : state.motion ? "PIR on" : "PIR off");
    } else {
      title("Health");
      char text[24];
      snprintf(text, sizeof(text), "Errors %lu %s", (unsigned long)errors, lastError);
      if (width(text) > 128) snprintf(text, sizeof(text), "Errors %lu", (unsigned long)errors);
      line(0); oled.print(text);
      line(1); oled.print("Chip "); oled.print(chipFahrenheit(), 0); oled.print(" F");
      line(2);
      if (sentAt == 0) oled.print("Not sent yet");
      else { oled.print("Sent "); oled.print((millis() - sentAt) / 1000); oled.print(" s ago"); }
    }
    oled.display();
  }

  void printStatus() {
    Serial.print("  up "); printUptime(Serial);
    Serial.print("  Bluetooth "); Serial.print(state.broadcasting ? "sending" : "STOPPED");
    for (int i = 0; i < info.sensorCount && i < MAX_SENSORS; i++) {
      Serial.print("  "); Serial.print(info.sensors[i].name);
      Serial.print(working[i] ? " OK" : " FAIL");
    }
    Serial.println(state.microphone ? "  Mic OK" : "  Mic FAIL");
    uint32_t free = freeMemory();
    Serial.print("  memory used ");   Serial.print(toKB(MEMORY_BYTES - free));
    Serial.print(" KB, free ");       Serial.print(toKB(free));
    Serial.print(" KB, lowest free "); Serial.print(toKB(lowestFree));
    Serial.println(" KB");
    Serial.print("  chip ");   Serial.print(chipFahrenheit(), 0);
    Serial.print(" F  errors "); Serial.print(errors);
    if (errors > 0) { Serial.print(", last was "); Serial.print(lastError); }
    Serial.println();
  }
};
