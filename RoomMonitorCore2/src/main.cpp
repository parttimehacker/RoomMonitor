// RoomMonitor for the M5Stack Core2 v1.1.
// Listens to RoomSensor broadcasts from the Nano and Feather sensors and shows them.
// Tap a room for details; tap again to go back.
// Goes dark when left alone; the first touch only wakes it.
// Sends the readings on to an MQTT broker if Wi-Fi is set up in secrets.h.
// In a room's details, hold the middle round button to adjust its temperature.
#include <M5Unified.h>
#include <NimBLEDevice.h>

#include "net.h"
#include "offsets.h"
#include "publish.h"
#include "rooms.h"
#include "ui.h"

struct Heard {
  Payload payload;
  int rssi;
};

static Room rooms[ROOM_COUNT];
static QueueHandle_t heardQueue;
static M5Canvas canvas(&M5.Display);
static int selectedRoom = -1;   // -1 = dashboard
static bool screenOn = true;
static uint32_t lastActivity = 0;

constexpr uint32_t ADJUST_TIMEOUT_MS = 60 * 1000;
constexpr uint32_t REPEAT_MS = 200;     // while - or + is held down
static bool adjusting = false;
static bool saveFailed = false;
static int offsetBefore = 0;            // restored on cancel
static uint32_t lastAdjustMs = 0;

// Runs on the Bluetooth task, so it only hands data to loop().
class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    if (!device->haveManufacturerData()) return;
    std::string data = device->getManufacturerData();
    Heard heard;
    if (decode((const uint8_t*)data.data(), data.size(), heard.payload)) {
      heard.rssi = device->getRSSI();
      xQueueSend(heardQueue, &heard, 0);
    }
  }
};
static ScanCallbacks scanCallbacks;

static void startScan() {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, true);   // true = report repeats too
  scan->setActiveScan(false);                     // listen only
  scan->setMaxResults(0);                         // don't store results
  scan->setInterval(100);
  scan->setWindow(net::enabled() ? 50 : 99);      // leave radio time for Wi-Fi
  scan->start(0, false);                          // 0 = forever
}

static void cancelAdjust() {
  if (!adjusting) return;
  setOffset(rooms[selectedRoom], offsetBefore);
  adjusting = false;
}

// Returns true if the screen needs redrawing.
static bool handleButtons() {
  if (selectedRoom < 0 || !rooms[selectedRoom].heard) return false;
  Room& room = rooms[selectedRoom];
  uint32_t now = millis();

  if (M5.BtnB.wasHold()) {
    lastAdjustMs = now;
    if (!adjusting) {
      offsetBefore = room.offsetTenths;
      saveFailed = false;
      adjusting = true;
    } else {
      saveFailed = !offsets::save(selectedRoom, room.offsetTenths);
      if (!saveFailed) {
        adjusting = false;
        Serial.printf("%s: offset %+.1f F saved\n", ROOMS[selectedRoom].name,
                      room.offsetTenths / 10.0f);
      }
    }
    return true;
  }
  if (!adjusting) return false;

  // Upside down, the left and right buttons trade places.
  auto& minus = SCREEN_ROTATION == 2 ? M5.BtnC : M5.BtnA;
  auto& plus = SCREEN_ROTATION == 2 ? M5.BtnA : M5.BtnC;
  bool repeat = now - lastAdjustMs >= REPEAT_MS;
  int direction = 0;
  if (minus.wasPressed() || (minus.isHolding() && repeat)) direction = -1;
  else if (plus.wasPressed() || (plus.isHolding() && repeat)) direction = 1;
  if (direction != 0) {
    setOffset(room, stepOffset(room.offsetTenths, direction, defaultOffset(selectedRoom)));
    lastAdjustMs = now;
    return true;
  }
  if (now - lastAdjustMs >= ADJUST_TIMEOUT_MS) {
    cancelAdjust();
    return true;
  }
  return false;
}

static void draw() {
  uint32_t now = millis();
  ui::Link mqtt = !net::enabled() ? ui::Link::Off
                  : net::connected() ? ui::Link::Up : ui::Link::Down;
  if (selectedRoom < 0) ui::drawDashboard(canvas, rooms, now, mqtt);
  else ui::drawDetail(canvas, rooms[selectedRoom], ROOMS[selectedRoom], now,
                      adjusting, saveFailed);
  canvas.pushSprite(0, 0);
}

static void screenOff() {
  screenOn = false;
  selectedRoom = -1;                  // wake up on the dashboard
  M5.Display.setBrightness(0);        // cuts power to the backlight
  M5.Display.fillScreen(TFT_BLACK);
  M5.Power.setLed(0);                 // the blue power light
}

static void screenWake() {
  screenOn = true;
  lastActivity = millis();
  draw();                             // draw first, so nothing stale shows
  M5.Display.setBrightness(SCREEN_BRIGHTNESS);
  M5.Power.setLed(255);
}

// True once each time a room starts an alert or goes silent.
static bool newProblem() {
  static bool hadProblem[ROOM_COUNT] = {};
  bool found = false;
  for (int i = 0; i < ROOM_COUNT; i++) {
    Status s = statusOf(rooms[i], ROOMS[i], millis());
    bool problem = s != Status::Ok && s != Status::Waiting;
    if (problem && !hadProblem[i]) found = true;
    hadProblem[i] = problem;
  }
  return found;
}

void setup() {
  auto config = M5.config();
  config.serial_baudrate = 115200;
  M5.begin(config);
  M5.Display.setRotation(SCREEN_ROTATION);
  M5.Display.setBrightness(SCREEN_BRIGHTNESS);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(320, 240)) {
    M5.Display.println("Not enough memory for the screen buffer");
    while (true) delay(1000);
  }

  offsets::load(rooms);
  M5.BtnB.setHoldThresh(800);

  heardQueue = xQueueCreate(16, sizeof(Heard));
  NimBLEDevice::init("");
  startScan();
  net::begin();
  lastActivity = millis();
  Serial.println("RoomMonitor listening");
}

void loop() {
  static uint32_t lastDraw = 0, lastHistory = 0;
  static int32_t lastSequence[ROOM_COUNT] = {-1, -1, -1, -1};

  M5.update();
  bool redraw = false;

  Heard heard;
  while (xQueueReceive(heardQueue, &heard, 0) == pdTRUE) {
    int i = heard.payload.room;
    updateRoom(rooms[i], heard.payload, heard.rssi, millis());
    if (lastSequence[i] != heard.payload.sequence) {   // new, not a repeat
      lastSequence[i] = heard.payload.sequence;
      redraw = true;
      Serial.printf("%s: %.1f F  %.0f%%  %d dBm  %.2f V\n", ROOMS[i].name,
                    rooms[i].temperatureF, rooms[i].humidity, heard.rssi,
                    rooms[i].batteryV);   // 0.00 V = not measured
    }
  }

  if (millis() - lastHistory >= HISTORY_EVERY_MS) {
    lastHistory = millis();
    for (int i = 0; i < ROOM_COUNT; i++) recordHistory(rooms[i], ROOMS[i], millis());
  }

  if (M5.Touch.getCount() > 0) {
    lastActivity = millis();            // the round buttons count too
    auto touch = M5.Touch.getDetail();
    if (!screenOn) {
      if (touch.wasPressed()) screenWake();
    // The round buttons are outside the 240-line screen; ignore them here.
    } else if (touch.wasPressed() && touch.y >= 0 && touch.y < 240) {
      if (adjusting) cancelAdjust();
      else selectedRoom = selectedRoom < 0 ? ui::tileAt(touch.x, touch.y) : -1;
      redraw = true;
    }
  }
  if (handleButtons()) redraw = true;

  if (newProblem() && WAKE_FOR_ALERTS) {
    lastActivity = millis();
    if (!screenOn) screenWake();
  }
  // Adjusting has its own timeout, which cancels it first.
  if (screenOn && !adjusting && SCREEN_OFF_AFTER_MS > 0 &&
      millis() - lastActivity >= SCREEN_OFF_AFTER_MS) {
    screenOff();
  }

  if (net::connected()) {
    static Publisher publisher;
    static uint32_t lastConnect = 0;
    uint32_t connect = net::connectCount();
    publisher.update(rooms, millis(), connect != lastConnect,
                     adjusting ? selectedRoom : -1, net::send);
    lastConnect = connect;
  }

  if (!NimBLEDevice::getScan()->isScanning()) startScan();

  if (screenOn && (redraw || millis() - lastDraw >= 1000)) {   // keeps the ages current
    lastDraw = millis();
    draw();
  }
  delay(10);
}
