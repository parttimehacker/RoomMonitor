# RoomSensorFeather

A room sensor built on the Adafruit Feather nRF52840 Sense. It sends the same broadcast as [RoomSensorNano](../RoomSensorNano), so the [RoomMonitorCore2](../RoomMonitorCore2) display can hear both kinds at once.

**This is the easier one to run on a battery.** The Feather has a battery connector, a charger and battery measurement built in.

See the [main README](../README.md) for how the whole project fits together.

## Parts

| Part | Notes |
| --- | --- |
| Adafruit Feather nRF52840 **Sense** | The Feather nRF52840 *Express* looks similar but has no sensors and won't work. |
| 2-position DIP switch | Sets the room number |
| USB cable to fit the board | Must carry data, not just power |
| PIR motion sensor | Optional |
| SSD1306 OLED display, 128 x 64, I2C | Optional. Shows the board's ID and status |
| 3.7 V LiPo battery with a 2-pin JST-PH plug | Optional |

## Wiring

![Adafruit Feather nRF52840 Sense pinout, USB connector up. DIP switch 1 on pin 5, DIP switch 2 on pin 6, optional PIR output on pin 9 and power for the PIR and display on 3V3, optional display on SDA and SCL, GND for the other side of the switches, and an optional LiPo in the battery connector.](../docs/feather-pinout.svg)

All signal pins are 3.3 V only.

### DIP switch

Wire switch 1 between pin 5 and GND, and switch 2 between pin 6 and GND. No resistors are needed.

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
| OUT | pin 9 |

**Power it from 3V3, never from 5 V, USB or a battery.** Its output is close to its supply voltage, and this board's pins can only take 3.3 V.

- Set the jumper to **S** for up to about 15 feet, or **L** for up to about 30 feet.
- Give it up to a minute to settle after power-up. It can report false motion until then.
- It lights up red when it sees motion, which you may not want in a bedroom.
- It is rated for 32 to 122 °F, so expect trouble outdoors in freezing weather. Keep it dry and out of direct sun.

Then make sure `PIR_PIN` is `9` in the sketch.

### Display (optional)

A 128 x 64 SSD1306 OLED with an I2C connection shows which board this is and how it is doing. The sketch finds it by itself, so the same sketch runs with or without one.

| Display pin | Connect to |
| --- | --- |
| GND | GND |
| VCC | **3V3** |
| SCL | SCL |
| SDA | SDA |

Unplug the board before wiring it. **Go by the labels on the display, not the order of its pins,** because some have GND and VCC the other way around. It shares these pins with the board's own sensors, which is fine because they all have different addresses.

### Battery (optional)

Plug a single-cell 3.7 V LiPo into the battery connector. It charges whenever USB is connected.

**Check the polarity first.** Some batteries have the same plug wired the other way around, and that can destroy the board. Compare the wires with the + and - marks beside the connector.

The board measures its own battery, so there is nothing else to wire. On USB power, the reading is the charging voltage.

**Charging warms the sensor.** The charger sits near the temperature sensor, so while the battery charges, the temperature reads high and the humidity reads low. Wait until the battery is full, plus about 30 minutes, before trusting the readings or calibrating.

## Settings

These are at the top of `RoomSensorFeather.ino`. **The sketch is set up for a board with both a PIR sensor and a battery,** so change these if yours has neither:

| Setting | As shipped | Meaning |
| --- | --- | --- |
| `PIR_PIN` | `9` | Set to `-1` with no PIR sensor, or the empty pin may report motion at random |
| `BATTERY_PIN` | `PIN_VBAT` | Set to `-1` with no battery, because the reading would be meaningless |
| `DISPLAY_OFF_AFTER_MS` | 5 minutes | How long the display stays on, or `0` for always |
| `LIGHT_SCALE` | `1.0` | Corrects this board's light reading. See [Light calibration](#light-calibration) |
| `VERSION` | `1.4` | Shown in the board's identification. Change it when you change the sketch. |

## Install

1. In the Arduino IDE, open **Preferences** and add this to **Additional boards manager URLs**:

   ```
   https://adafruit.github.io/arduino-board-index/package_adafruit_index.json
   ```

2. In **Boards Manager**, install **Adafruit nRF52**.
3. In **Library Manager**, install these, and accept any extra libraries they ask for:
   - Adafruit APDS9960
   - Adafruit BMP280
   - Adafruit SHT31
   - Adafruit LSM6DS
   - Adafruit NeoPixel
   - Adafruit SSD1306. It is needed even without a display.
4. Open `RoomSensorFeather.ino` and choose the board **Adafruit Feather nRF52840 Sense** and its port.
5. Click **Upload**.

Bluetooth and microphone support come with the board package. The sketch detects which of the two motion chips Adafruit has used on this board.

## Check that it works

Open the Serial Monitor at 115200 baud. After 10 seconds you should see a line like this, then another every 10 seconds:

```
room 1  temp F 74.8  humidity 38.2  hPa 1013.2  light 812  sound avg 42.0 peak 61.0  vibration g 0.004  motion no  battery 3.91 V
```

Each time you open the Serial Monitor, it first shows the board's identification:

```
board         Feather nRF52840 Sense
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
| The red light blinks quickly | A sensor didn't start. The Serial Monitor says which one. |
| "Sensor read failed" | The board stops broadcasting until readings work again. Unplug it, including the battery, and restart it. |
| Temperature is much too high | Is the battery charging? See [Battery](#battery-optional). |
| Motion appears at random | Set `PIR_PIN` to `-1` if there is no PIR sensor. If there is one, try the **S** jumper setting. |
| **Errors** keeps going up | The name beside it is the last check that failed. "send" means a broadcast didn't go out. |
| The display stays blank | It turns off after 5 minutes, so press reset. If it is still blank, check its wiring, and that it is an SSD1306. The Serial Monitor shows whether it was found. |
| Wrong room number | Check that each switch connects its pin to GND when it is on. |

## Privacy

The microphone is used only to measure loudness. No audio is stored or sent.
