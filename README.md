# RoomMonitor

Room environment sensors for the house, with one display that shows every room.

Each sensor broadcasts its readings over Bluetooth LE every 10 seconds. An M5Stack Core2 listens and shows up to four rooms. There is no pairing, Wi-Fi or server.

| Folder | Runs on | Build with |
| --- | --- | --- |
| `RoomSensorNano` | Arduino Nano 33 BLE Sense (Rev1) | Arduino IDE |
| `RoomSensorFeather` | Adafruit Feather nRF52840 Sense | Arduino IDE |
| `RoomMonitorCore2` | M5Stack Core2 v1.1 | PlatformIO |

The plain Feather nRF52840 Express has no sensors and won't work.

## What it measures

- Temperature (°F), humidity and pressure
- Light, as a raw sensor count, not lux
- Sound level, average and loudest. The dB values are relative, not calibrated. The microphone only measures loudness; no audio is stored or sent.
- Vibration of the board
- Motion, if a PIR sensor is fitted
- Battery voltage, if a battery is fitted

## Getting started

1. Open `RoomMonitorCore2` in PlatformIO and upload it to the Core2.
2. Open a sensor sketch in the Arduino IDE. Install the board package and libraries listed at the top of the sketch, then upload it.
3. Set the sensor's DIP switch to its room number. Each sensor needs a different one.

If you change the broadcast format, update the Core2 first so it can read the new version.

## Room numbers

A 2-position DIP switch picks the room:

| Switch 1 | Switch 2 | Room | Default name |
| --- | --- | --- | --- |
| off | off | 0 | Living room |
| on | off | 1 | Bedroom |
| off | on | 2 | Kitchen |
| on | on | 3 | Garage |

Each switch connects its pin to GND when it is on:

| Board | Switch 1 | Switch 2 |
| --- | --- | --- |
| Nano | pin D3 | pin D4 |
| Feather | pin 5 | pin 6 |

No resistors are needed.

## Pinouts

Both boards are shown from the top, with the USB connector up. The highlighted pins are the ones this project uses.

### Nano

![Arduino Nano 33 BLE Sense pinout. DIP switch 1 on D3, DIP switch 2 on D4, optional PIR output on D2, optional battery divider on A0, and GND for the other side of the switches.](docs/nano-pinout.svg)

### Feather

![Adafruit Feather nRF52840 Sense pinout. DIP switch 1 on pin 5, DIP switch 2 on pin 6, optional PIR output on pin 9, GND for the other side of the switches, and an optional LiPo in the battery connector.](docs/feather-pinout.svg)

A PIR sensor also needs power. Check what voltage yours needs, and make sure its output never goes above 3.3 V. Set `PIR_PIN` to match: 2 on the Nano, 9 on the Feather.

## Settings

Room names, starting temperature offsets, alert limits and low-battery levels, screen brightness and the screen-off time are in `RoomMonitorCore2/include/config.h`.

The boards warm their own sensors, which makes the temperature read high and the humidity read low. The Core2 corrects this with a temperature offset for each room, and adjusts the humidity to match.

To set an offset on the Core2:

1. Put a good thermometer beside the sensor and give both time to settle.
2. Tap the room, then hold the middle round button until the offset panel appears.
3. Tap the left or right round button to change the offset by 0.5 °F. Hold it down to change faster.
4. Hold the middle button again to save, or tap the screen to cancel.

Saved offsets survive power loss and normal uploads, but not a full flash erase. A room with nothing saved uses `tempOffsetF` from `config.h`. To go back to that value, set the offset to match it and save.

The offset belongs to the room number, not the board, so set it again if you swap boards.

Don't calibrate while a battery is charging, because the charger adds heat that changes over time.

These are set at the top of each sensor sketch:

- `PIR_PIN`: the pin of a PIR motion sensor, or `-1` for none
- `BATTERY_PIN`: the pin that measures the battery, or `-1` for none

## Batteries

**Feather:** plug a LiPo into the battery connector and set `BATTERY_PIN` to `PIN_VBAT`. On USB power it shows the charging voltage.

**Nano:** needs two resistors.

```
battery + --- R_TOP --- A0 --- R_BOTTOM --- GND
```

| Battery | R_TOP | R_BOTTOM |
| --- | --- | --- |
| Up to 5 V (one LiPo cell) | 100k | 100k |
| Up to 9 V (two LiPo cells) | 220k | 100k |

Set `BATTERY_PIN` to `A0`, and set `R_TOP_K` and `R_BOTTOM_K` to match. **A0 must never see more than 3.3 V.**

The Nano's VIN pin needs at least 4.5 V, so one 3.7 V LiPo can't power it directly. Use a 5 V boost converter or two cells in series.

## The display

![Two Core2 screens. On the left, the main screen with four room tiles: Living room and Bedroom with yellow Motion labels, Kitchen in red marked Too hot, and Garage outlined in amber marked No signal. On the right, the Living room page with its readings and temperature graph.](docs/core2-screens.png)

*Sample readings, to show what each screen can look like.*

### Main screen (left)

Each room has a tile with its temperature and humidity. The top line shows how many rooms are reporting. In the picture:

- **Living room** has a yellow **Motion** label, because its sensor saw movement in the last report.
- **Bedroom** also has motion. The amber battery icon means its battery is low.
- **Kitchen** is red because it is too hot. Too cold and too humid also turn a tile red. The warning takes the place of the Motion label, so open the room's page to check for motion.
- **Garage** has an amber outline because nothing has been heard from it for more than 2 minutes. It shows the last temperature received and how long ago that was.

A room that has never been heard shows "Waiting...".

### Room page (right)

Tap a tile to open that room's page, and tap the screen again to go back. The page shows:

- Temperature, humidity, pressure and battery voltage on the left
- Light, sound, vibration, motion, Bluetooth signal strength and the temperature offset on the right. "Yes" next to Motion is yellow when there is movement.
- How long ago the last report arrived, at the top right
- A temperature graph along the bottom, covering up to 24 hours

Battery voltage and motion appear only if the sensor sends them. Reports come every 10 seconds, so motion can take that long to appear or clear.

### Going dark

After 1 minute without a touch, the Core2 turns off its screen, backlight and blue power light, so it can sit in a dark room. It keeps collecting readings. Touch the screen to wake it; the first touch only wakes it, and it always opens on the main screen.

Change this in `config.h`:

- `SCREEN_OFF_AFTER_MS`: how long to wait, or `0` to stay on
- `SCREEN_BRIGHTNESS`: brightness when awake, 1 to 255
- `WAKE_FOR_ALERTS`: `true` lights the screen when a room gets too hot, too cold or too humid, or stops reporting. It is off by default, so problems show only when you wake the screen.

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

## License

[CC0 1.0 Universal](LICENSE). Public domain.
