# RoomMonitorCore2

The display for the project, built on an M5Stack Core2. It listens for the room sensors over Bluetooth LE, shows up to four rooms, and can pass the readings on to an MQTT broker over Wi-Fi.

See the [main README](../README.md) for how the whole project fits together, and what the screens show.

## Parts

| Part | Notes |
| --- | --- |
| M5Stack Core2 v1.1 | The only version this has been tested on |
| USB-C cable | Must carry data, not just power |
| At least one room sensor | [RoomSensorNano](../RoomSensorNano) or [RoomSensorFeather](../RoomSensorFeather) |
| MQTT broker, such as Mosquitto | Optional |

There is nothing to wire.

## Install

This one uses PlatformIO in VS Code, not the Arduino IDE. You also need [Git](https://git-scm.com), because PlatformIO uses it to download the libraries.

1. Install the **PlatformIO IDE** extension in VS Code.
2. Open this folder, the one containing `platformio.ini`. Opening the folder above it won't work.
3. Check the room names and limits in `include/config.h`.
4. If you want MQTT, set up `secrets.h` as described in [Wi-Fi and MQTT](#wi-fi-and-mqtt).
5. Click the **right arrow** in the bottom bar to build and upload.

The first build downloads the ESP32 tools, so give it several minutes. Library versions are fixed in `platformio.ini`. This was built with PlatformIO Core 6.1.18; newer ESP32 platform versions than the one listed may need a newer PlatformIO.

## Check that it works

Open the serial monitor with the **plug** icon, at 115200 baud. With Wi-Fi set up and one sensor running, you should see something like this:

```
RoomMonitor listening
Wi-Fi connected, address 192.168.1.50
MQTT connected
Living room: 71.4 F  45%  -61 dBm  3.91 V
```

`3.91 V` is the sensor's battery, and `0.00 V` means it isn't measured. Rooms that haven't been heard yet show "Waiting..." on the screen.

## Settings

Everything you're likely to change is in `include/config.h`.

**For each room.** The position in the list is the sensor's DIP switch number, 0 to 3:

| Setting | Meaning |
| --- | --- |
| `name` | Shown on the screen |
| `topic` | Its MQTT location |
| `tempOffsetF` | Starting temperature correction, used until you save one on the Core2 |
| `tooColdF`, `tooHotF`, `tooHumid` | The tile turns red beyond these |
| `lowBattery` | Volts. About `3.5` for one LiPo cell, `7.0` for two |

**For the display and MQTT:**

| Setting | As shipped | Meaning |
| --- | --- | --- |
| `SCREEN_OFF_AFTER_MS` | 1 minute | Time before the screen goes dark, or `0` to stay on |
| `SCREEN_BRIGHTNESS` | `128` | 1 to 255 |
| `WAKE_FOR_ALERTS` | `false` | `true` lights the screen when a room gets too hot, too cold or too humid, or stops reporting |
| `SCREEN_ROTATION` | `0` | `2` turns the picture upside down |
| `SILENT_AFTER_MS` | 2 minutes | How long before a room shows "No signal" |
| `MQTT_HOST`, `MQTT_PORT` | `alpha.local`, `1883` | Your broker |
| `PUBLISH_EVERY_MS` | 1 minute | How often readings go to MQTT |

## Using it

- **Open a room:** tap its tile. Tap the screen again to go back.
- **Wake the screen:** touch it anywhere. The first touch only wakes it.

After a minute without a touch, the screen, backlight and blue power light all turn off, so it can sit in a dark room. It keeps collecting and sending readings.

### Calibrating a room

The sensor boards warm themselves, so the temperature reads high and the humidity reads low. The Core2 corrects this with an offset for each room, and adjusts the humidity to match.

The round buttons in these steps are the three small circles printed just below the screen. They respond to touch and don't click.

1. Put a good thermometer beside the sensor and give both time to settle. If the sensor has a battery, make sure it isn't charging.
2. Tap the room, then hold the middle round button until the offset panel appears.
3. Tap the left or right round button to change the offset by 0.5 °F. Hold it down to change faster.
4. Hold the middle button again to save, or tap the screen to cancel.

Saved offsets survive power loss and normal uploads, but not a full flash erase. To go back to the value in `config.h`, set the offset to match it and save. The offset belongs to the room number, not the board, so set it again if you swap boards.

## Wi-Fi and MQTT

Both are optional. Without them, everything else works as usual.

1. In `include`, copy `secrets.example.h` to `secrets.h`.
2. Put your Wi-Fi name and password in `secrets.h`. The Core2 only supports 2.4 GHz Wi-Fi. Git ignores this file, so your password stays off GitHub.
3. Set `MQTT_HOST` in `config.h` to your broker. It must accept connections without a username or password.
4. Upload to the Core2.

The top of the main screen shows **MQTT** in gray when it's connected and amber when it isn't. The topics are listed in the [main README](../README.md#mqtt-topics). To watch the messages:

```
mosquitto_sub -h alpha.local -t "diy/#" -v
```

## Troubleshooting

| Problem | Try this |
| --- | --- |
| No checkmark or arrow in the bottom bar | You opened the wrong folder. Open the one containing `platformio.ini`. |
| "IncompatiblePlatform" error | Use the `platform` line exactly as it is in `platformio.ini`. |
| No port found | Try another USB cable. If that doesn't help, install the CH9102 USB driver from M5Stack. |
| A room stays on "Waiting..." | Check the sensor's Serial Monitor, its DIP switch, and that it is within Bluetooth range. |
| A room often shows "No signal" | Move the sensor or the Core2 closer. |
| **MQTT** stays amber | The serial monitor shows whether Wi-Fi or the broker is the problem. If only the broker fails, try its IP address in `MQTT_HOST`. |
| The screen is black | Touch it. It goes dark after a minute. |

## Where things are in the code

| File | What it does |
| --- | --- |
| `src/main.cpp` | Listens for Bluetooth, handles touches and draws the screen |
| `include/config.h` | Settings |
| `include/rooms.h` | Decodes broadcasts, applies offsets, checks limits and keeps the temperature history |
| `include/ui.h` | Draws both screens |
| `include/offsets.h` | Saves the offsets |
| `include/publish.h` | Decides what to send to MQTT and when |
| `include/net.h` | Wi-Fi and the MQTT connection |
