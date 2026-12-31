# RoomMonitor

Room environment sensors for the house, with one display that shows every room.

Each sensor broadcasts its readings over Bluetooth LE every 10 seconds. An M5Stack Core2 listens and shows up to four rooms. There is no pairing. If you set up Wi-Fi, the Core2 also sends the readings to an MQTT broker, and a Raspberry Pi can save them and show a web page with graphs, recent activity and comparisons between rooms.

| Build guide | Runs on | Build with |
| --- | --- | --- |
| [RoomSensorNano](RoomSensorNano) | Arduino Nano 33 BLE Sense (Rev1) | Arduino IDE |
| [RoomSensorFeather](RoomSensorFeather) | Adafruit Feather nRF52840 Sense | Arduino IDE |
| [RoomMonitorCore2](RoomMonitorCore2) | M5Stack Core2 v1.1 | PlatformIO |
| [RoomMonitorServer](RoomMonitorServer) (optional) | Raspberry Pi, with Apache and Django | An install script |

Each guide has the parts, wiring, settings, installation and troubleshooting for that device.

## What it measures

- Temperature (°F), humidity and pressure
- Light, as a raw sensor count, not lux
- Sound level, average and loudest. The dB values are relative, not calibrated. The microphone only measures loudness; no audio is stored or sent.
- Vibration of the board
- Motion, if a PIR sensor is fitted
- Battery voltage, if a battery is fitted

## Getting started

You need one Core2 and at least one sensor. The two kinds of sensor work together, so you can mix them. For a battery-powered sensor, the Feather is easier.

1. Build the display: [RoomMonitorCore2](RoomMonitorCore2).
2. Build a sensor: [RoomSensorNano](RoomSensorNano) or [RoomSensorFeather](RoomSensorFeather).
3. Set the sensor's DIP switch to its room number. It should appear on the Core2 within about 10 seconds.
4. [Calibrate the room](RoomMonitorCore2/README.md#calibrating-a-room), because the boards warm their own sensors.
5. For history, graphs, security and analytics pages, set up [RoomMonitorServer](RoomMonitorServer).

## Room numbers

A 2-position DIP switch picks the room:

| Switch 1 | Switch 2 | Room | Default name |
| --- | --- | --- | --- |
| off | off | 0 | Living room |
| on | off | 1 | Bedroom |
| off | on | 2 | Back Door |
| on | on | 3 | Garage |

Each sensor needs a different number. The names are set in the Core2's `config.h`.

## The display

![Two Core2 screens. On the left, the main screen with four room tiles: Living room and Bedroom with yellow Motion labels, Back Door in red marked Too cold, and Garage outlined in amber marked No signal. On the right, the Living room page with its readings and temperature graph.](docs/core2-screens.png)

*Sample readings, to show what each screen can look like.*

### Main screen (left)

Each room has a tile with its temperature and humidity. The top line shows how many rooms are reporting. If Wi-Fi is set up, it also shows **MQTT**: gray when connected to the broker, amber when not. In the picture:

- **Living room** has a yellow **Motion** label, because its sensor saw movement in the last report.
- **Bedroom** also has motion. The amber battery icon means its battery is low.
- **Back Door** is red because it is too cold. Too hot and too humid also turn a tile red. The warning takes the place of the Motion label, so open the room's page to check for motion.
- **Garage** has an amber outline because nothing has been heard from it for more than 2 minutes. It shows the last temperature received and how long ago that was.

A room that has never been heard shows "Waiting...".

### Room page (right)

Tap a tile to open that room's page, and tap the screen again to go back. The page shows:

- Temperature, humidity, pressure and battery voltage on the left
- Light, sound, vibration, motion, Bluetooth signal strength and the temperature offset on the right. "Yes" next to Motion is yellow when there is movement.
- How long ago the last report arrived, at the top right
- A temperature graph along the bottom, covering up to 24 hours

Battery voltage and motion appear only if the sensor sends them. Reports come every 10 seconds, so motion can take that long to appear or clear.

## MQTT topics

The Core2 can send every room's readings to an MQTT broker over Wi-Fi. To set it up, see [Wi-Fi and MQTT](RoomMonitorCore2/README.md#wi-fi-and-mqtt).

Each room has a location, set in `config.h`:

| Room | Location |
| --- | --- |
| Living room | `diy/main/living` |
| Bedroom | `diy/upper/bedroom` |
| Back Door | `diy/main/outdoor` |
| Garage | `diy/main/garage` |

Each value is a plain text message under that location, for example `diy/upper/bedroom/temperature`:

| Topic | Example | Meaning |
| --- | --- | --- |
| `temperature` | `71.4` | °F, with the offset applied |
| `humidity` | `45.0` | Percent, corrected to match |
| `pressure` | `101.3` | kPa |
| `light` | `812` | Raw count, not lux |
| `sound` | `42.0` | Average, relative dB |
| `soundPeak` | `61.0` | Loudest, relative dB |
| `vibration` | `0.035` | g |
| `battery` | `3.91` | Volts, only if a battery is measured |
| `motion` | `1` or `0` | Only if a PIR sensor is fitted |
| `status` | `online` or `offline` | Offline after 2 minutes without a report |

`motion` and `status` are sent when they change. The rest are sent once a minute. While a room is being calibrated, its readings are held back until you save or cancel.

`diy/roommonitor/status` is `online` or `offline` for the Core2 itself. The broker sends `offline` if the Core2 disappears.

All messages are retained, so a new subscriber gets the latest values right away. Check a room's `status` before trusting them.

## Broadcast format

Readings travel in the advertisement's manufacturer data, after company ID `0xFFFF`, which is reserved for testing. The payload is version 3: 23 bytes, little-endian. Bluetooth leaves room for 24.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | 2 bytes | `RS` |
| 2 | uint8 | Version (3) |
| 3 | uint8 | Room (0 to 3) |
| 4 | uint16 | Sequence number |
| 6 | int16 | Temperature, 0.01 °F |
| 8 | uint16 | Humidity, 0.01 % |
| 10 | uint16 | Pressure, 0.1 hPa |
| 12 | uint16 | Light, raw count |
| 14 | uint16 | Average sound, 0.1 dB |
| 16 | uint16 | Loudest sound, 0.1 dB |
| 18 | uint16 | Vibration, 0.001 g |
| 20 | uint8 | Motion: 0 no, 1 yes, 255 no PIR |
| 21 | uint16 | Battery, 0.001 V, 0 = not measured |

The Core2 also accepts version 2, which is the same without the battery field.

If you change the format, update the Core2 first so it can read the new version.

## Adding your own sensor

Any board that can send a Bluetooth LE advertisement can be a room sensor. It needs to:

- Broadcast the 23 bytes above as manufacturer data, at least once a second. Repeats of the same reading are fine.
- Add 1 to the sequence number for each new reading.
- Send a new reading about every 10 seconds. After 2 minutes of silence, the Core2 shows "No signal".
- Use a room number from 0 to 3 that no other sensor is using.

Send real values for temperature, humidity and pressure. For anything your board can't measure, send 255 for motion and 0 for the rest.

This is a complete example for boards that work with the ArduinoBLE library. Replace the fixed values with your own readings:

```cpp
#include <ArduinoBLE.h>

struct __attribute__((packed)) Payload {
  uint8_t magic0, magic1, version, room;
  uint16_t sequence;
  int16_t temperature;    // 0.01 F
  uint16_t humidity;      // 0.01 %
  uint16_t pressure;      // 0.1 hPa
  uint16_t light, soundAverage, soundPeak, vibration;
  uint8_t motion;         // 255 = no PIR
  uint16_t batteryMv;     // 0 = not measured
};

// Room 3. Keep this global, because ArduinoBLE holds a pointer to it.
Payload payload = {'R', 'S', 3, 3, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0};

void setup() {
  while (!BLE.begin()) delay(1000);
  BLE.setConnectable(false);
  BLE.setAdvertisingInterval(800);   // twice a second
}

void loop() {
  payload.sequence++;
  payload.temperature = 7140;        // 71.40 F
  payload.humidity = 4500;           // 45.00 %
  payload.pressure = 10132;          // 1013.2 hPa

  BLE.stopAdvertise();
  BLE.setManufacturerData(0xFFFF, (const uint8_t*)&payload, sizeof(payload));
  BLE.advertise();

  unsigned long start = millis();
  while (millis() - start < 10000) BLE.poll();
}
```

## License

[CC0 1.0 Universal](LICENSE). Public domain.
