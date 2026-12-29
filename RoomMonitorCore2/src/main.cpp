// RoomMonitor for the M5Stack Core2 v1.1.
// Listens to RoomSensor broadcasts from the Nano and Feather sensors and shows them.
// Tap a room for details; tap again to go back.
#include <M5Unified.h>
#include <NimBLEDevice.h>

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
  scan->setWindow(99);
  scan->start(0, false);                          // 0 = forever
}

static void draw() {
  uint32_t now = millis();
  if (selectedRoom < 0) ui::drawDashboard(canvas, rooms, now);
  else ui::drawDetail(canvas, rooms[selectedRoom], ROOMS[selectedRoom], now);
  canvas.pushSprite(0, 0);
}

void setup() {
  auto config = M5.config();
  config.serial_baudrate = 115200;
  M5.begin(config);
  M5.Display.setRotation(SCREEN_ROTATION);
  M5.Display.setBrightness(128);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(320, 240)) {
    M5.Display.println("Not enough memory for the screen buffer");
    while (true) delay(1000);
  }

  heardQueue = xQueueCreate(16, sizeof(Heard));
  NimBLEDevice::init("");
  startScan();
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
    auto touch = M5.Touch.getDetail();
    if (touch.wasPressed()) {
      selectedRoom = selectedRoom < 0 ? ui::tileAt(touch.x, touch.y) : -1;
      redraw = true;
    }
  }

  if (!NimBLEDevice::getScan()->isScanning()) startScan();

  if (redraw || millis() - lastDraw >= 1000) {   // keeps the ages current
    lastDraw = millis();
    draw();
  }
  delay(10);
}
