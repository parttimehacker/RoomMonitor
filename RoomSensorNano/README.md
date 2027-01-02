# RoomSensorNano

A battery- or USB-powered room sensor built on the Arduino Nano 33 BLE Sense. Every 10 seconds it reads its sensors and broadcasts the results over Bluetooth LE. Nothing pairs with it; the [RoomMonitorCore2](../RoomMonitorCore2) display just listens.

See the [main README](../README.md) for how the whole project fits together.

## Parts

| Part | Notes |
| --- | --- |
| Arduino Nano 33 BLE **Sense**, Rev1 | The plain Nano 33 BLE has no temperature, light or sound sensors. Rev2 uses different temperature and motion chips, so this sketch won't work on it without changes. |
| 2-position DIP switch | Sets the room number |
| Micro-USB cable | Must carry data, not just power |
| PIR motion sensor | Optional |
| SSD1306 OLED display, 128 x 64, I2C | Optional. Shows the board's ID and status |
| Battery and two resistors | Optional, see [Battery](#battery-optional) |

**Not sure which revision you have?** If the sketch stops with "Temperature and humidity sensor failed", you probably have a Rev2.

## Wiring

![Arduino Nano 33 BLE Sense pinout, USB connector up. DIP switch 1 on D3, DIP switch 2 on D4, optional PIR output on D2 and power for the PIR and display on 3V3, optional display on A4 and A5, optional battery divider on A0, and GND for the other side of the switches.](../docs/nano-pinout.svg)

All pins are 3.3 V only.

### DIP switch

Wire switch 1 between D3 and GND, and switch 2 between D4 and GND. No resistors are needed.

| Switch 1 | Switch 2 | Room |
| --- | --- | --- |
| off | off | 0 |
| on | off | 1 |
| off | on | 2 |
| on | on | 3 |

Give every sensor a different number. You can change it while the board is running; it takes effect within 10 seconds.

### PIR motion sensor (optional)

This project uses the [Parallax PIR Sensor with LED Signal](https://www.parallax.com/products/pir-sensor-with-led-signal), part 555-28027, Rev B.

| PIR pin | Connect to |
| --- | --- |
| GND | GND |
| Vcc | **3V3** |
| OUT | D2 |

**Power it from 3V3, never from 5 V, USB or a battery.** Its output is close to its supply voltage, and this board's pins can only take 3.3 V.

- Set the jumper to **S** for up to about 15 feet, or **L** for up to about 30 feet.
- Give it up to a minute to settle after power-up. It can report false motion until then.
- It lights up red when it sees motion, which you may not want in a bedroom.
- It is rated for 32 to 122 °F, so expect trouble outdoors in freezing weather. Keep it dry and out of direct sun.

Then set `PIR_PIN` to `2` in the sketch.

### Display (optional)

A 128 x 64 SSD1306 OLED with an I2C connection shows which board this is and how it is doing. The sketch finds it by itself, so the same sketch runs with or without one.

| Display pin | Connect to |
| --- | --- |
| GND | GND |
| VCC | **3V3** |
| SCL | A5 |
| SDA | A4 |

Unplug the board before wiring it. **Go by the labels on the display, not the order of its pins,** because some have GND and VCC the other way around.

### Battery (optional)

The Nano can't charge a battery or measure one by itself.

**Powering it:** VIN needs at least 4.5 V, so one 3.7 V LiPo can't power the board directly. Use a 5 V boost converter, or two cells in series.

**Measuring it:** add two resistors so the battery voltage is safe for the A0 pin:

```
battery + --- R_TOP --- A0 --- R_BOTTOM --- GND
```

| Battery | R_TOP | R_BOTTOM |
| --- | --- | --- |
| Up to 5 V (one LiPo cell) | 100k | 100k |
| Up to 9 V (two LiPo cells) | 220k | 100k |

**A0 must never see more than 3.3 V.** Check it with a multimeter before connecting it to the board. Then set `BATTERY_PIN`, `R_TOP_K` and `R_BOTTOM_K` in the sketch.

For two cells, also set that room's `lowBattery` to about `7.0` in the Core2's `config.h`.

## Settings

These are at the top of `RoomSensorNano.ino`:

| Setting | As shipped | Meaning |
| --- | --- | --- |
| `PIR_PIN` | `-1` | `2` if a PIR sensor is fitted, `-1` if not |
| `BATTERY_PIN` | `-1` | `A0` if the resistors are fitted, `-1` if not |
| `DISPLAY_OFF_AFTER_MS` | 5 minutes | How long the display stays on, or `0` for always |
| `LIGHT_SCALE` | `1.0` | Corrects this board's light reading. See [Light calibration](#light-calibration) |
| `VERSION` | `1.4` | Shown in the board's identification. Change it when you change the sketch. |
| `R_TOP_K`, `R_BOTTOM_K` | `100`, `100` | Your resistor values, in thousands of ohms |

## Install

1. In the Arduino IDE, open **Boards Manager** and install **Arduino Mbed OS Nano Boards**.
2. In **Library Manager**, install:
   - ArduinoBLE
   - Arduino_HTS221
   - Arduino_LPS22HB
   - Arduino_APDS9960
   - Arduino_LSM9DS1
   - Adafruit SSD1306, accepting the extra libraries it asks for. It is needed even without a display.
3. Open `RoomSensorNano.ino` and choose the board **Arduino Nano 33 BLE** and its port.
4. Click **Upload**.

## Check that it works

Open the Serial Monitor at 115200 baud. After 10 seconds you should see a line like this, then another every 10 seconds:

```
room 1  temp F 74.8  humidity 38.2  hPa 1013.2  light 812  sound avg 42.0 peak 61.0  vibration g 0.004  motion n/a  battery n/a
```

Each time you open the Serial Monitor, it first shows the board's identification:

```
board         Nano 33 BLE Sense
id            3F2A91C47B10D5E8
version       1.4, built Jan  1 2027
room          1
last restart  Reset button
display       found at 0x3C
```

Three more lines follow each reading, with the time since startup, the state of every sensor, the memory in use, the processor's temperature and the number of errors:

```
  up 0d 00:12  Bluetooth sending  Temp OK  Press OK  Light OK  Move OK  Mic OK
  memory used 82 KB, free 174 KB, lowest free 171 KB
  chip 88 F  errors 0
```

The temperature reads a few degrees high because the board warms its own sensor. The Core2 corrects for that; see [Calibrating a room](../RoomMonitorCore2/README.md#calibrating-a-room).

## Board status

This information appears on the Serial Monitor and the display. It is not broadcast, so the Core2 doesn't show it.

![Six display pages: room, board ID, status, memory, sensors and health.](../docs/board-display.png)

The display changes page every 4 seconds:

- **Room:** the board model, the sketch version and when it was compiled.
- **Board ID:** set at the factory and different on every board. The third line is why the board last started.
- **Status:** time since it started, whether it is broadcasting and its sensors are OK, and battery voltage.
- **Memory:** how much is used and free, out of 256 KB, and the lowest free amount seen since startup. Used includes what Bluetooth sets aside. If **Lowest** keeps falling for days, the sketch has a memory leak.
- **Sensors:** a tick or a cross for each one, checked every 10 seconds. **Move** is the motion chip that measures vibration. The sketch can't tell whether a PIR is connected, so **PIR** shows its signal if one is set up.
- **Health:** how many checks have failed since startup and which was the last, the processor's own temperature, and the time since the last broadcast. That should count up to about 10 and start again.

It turns off after 5 minutes. Press the reset button or change the room number to see it again. It stays on while anything is wrong, and if a sensor fails at startup, it says which one.

The processor always runs warmer than the room, so don't use its temperature as a room reading. It shows how much the board is warming its own temperature sensor.

## Light calibration

The light reading is a count, not lux. The Nano and Feather use the same sensor settings, but each sensor and case still differs a little. To make your boards agree:

1. Set `LIGHT_SCALE` to `1.0` on every board and upload.
2. Put the boards side by side, facing the same way, in steady light. Avoid shadows and direct sun.
3. Wait for two or three readings, then note each board's `light` value on the Serial Monitor or SensorSuite.
4. Pick one board as the reference. For each of the others, divide the reference's reading by that board's reading. If the reference reads 1000 and this board reads 900, its scale is 1000 / 900 = 1.11.
5. Set that as `LIGHT_SCALE` in the sketch and upload it to that board only.

**Each board has its own number.** Before you upload to a different board, set its own `LIGHT_SCALE` again. Keep a note of each board's ID and scale.

After this, set each room's **Dim from** and **Bright from** on the server. See [RoomMonitorServer](../RoomMonitorServer/README.md#light-levels).

## Troubleshooting

| Problem | Try this |
| --- | --- |
| Upload fails or there's no port | Double-press the reset button, then choose the port again. Try another USB cable. |
| The orange light blinks quickly | A sensor didn't start. The Serial Monitor says which one. |
| **Errors** keeps going up | The name beside it is the last check that failed. "send" means a broadcast didn't go out. |
| The display stays blank | It turns off after 5 minutes, so press reset. If it is still blank, check its wiring, and that it is an SSD1306. The Serial Monitor shows whether it was found. |
| Wrong room number | Check that each switch connects its pin to GND when it is on. |
| Two sensors take turns in one tile | They have the same room number. |
| Battery voltage is wrong | Check that the resistor settings match the ones you fitted. |
| Works on the Serial Monitor, but not on the Core2 | Move them closer together, and make sure the Core2 has the latest code. |

## Privacy

The microphone is used only to measure loudness. No audio is stored or sent.
