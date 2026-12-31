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
| Battery and two resistors | Optional, see [Battery](#battery-optional) |

**Not sure which revision you have?** If the sketch stops with "Temperature/humidity sensor failed", you probably have a Rev2.

## Wiring

![Arduino Nano 33 BLE Sense pinout, USB connector up. DIP switch 1 on D3, DIP switch 2 on D4, optional PIR output on D2 and PIR power on 3V3, optional battery divider on A0, and GND for the other side of the switches.](../docs/nano-pinout.svg)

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
| `R_TOP_K`, `R_BOTTOM_K` | `100`, `100` | Your resistor values, in thousands of ohms |

## Install

1. In the Arduino IDE, open **Boards Manager** and install **Arduino Mbed OS Nano Boards**.
2. In **Library Manager**, install:
   - ArduinoBLE
   - Arduino_HTS221
   - Arduino_LPS22HB
   - Arduino_APDS9960
   - Arduino_LSM9DS1
3. Open `RoomSensorNano.ino` and choose the board **Arduino Nano 33 BLE** and its port.
4. Click **Upload**.

## Check that it works

Open the Serial Monitor at 115200 baud. After 10 seconds you should see a line like this, then another every 10 seconds:

```
room 1  temp F 74.8  humidity 38.2  hPa 1013.2  light 812  sound avg 42.0 peak 61.0  vibration g 0.004  motion n/a  battery n/a
```

The temperature reads a few degrees high because the board warms its own sensor. The Core2 corrects for that; see [Calibrating a room](../RoomMonitorCore2/README.md#calibrating-a-room).

## Troubleshooting

| Problem | Try this |
| --- | --- |
| Upload fails or there's no port | Double-press the reset button, then choose the port again. Try another USB cable. |
| The orange light blinks quickly | A sensor didn't start. The Serial Monitor says which one. |
| Wrong room number | Check that each switch connects its pin to GND when it is on. |
| Two sensors take turns in one tile | They have the same room number. |
| Battery voltage is wrong | Check that the resistor settings match the ones you fitted. |
| Works on the Serial Monitor, but not on the Core2 | Move them closer together, and make sure the Core2 has the latest code. |

## Privacy

The microphone is used only to measure loudness. No audio is stored or sent.
