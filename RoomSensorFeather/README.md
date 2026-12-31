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
| 3.7 V LiPo battery with a 2-pin JST-PH plug | Optional |

## Wiring

![Adafruit Feather nRF52840 Sense pinout, USB connector up. DIP switch 1 on pin 5, DIP switch 2 on pin 6, optional PIR output on pin 9 and PIR power on 3V3, GND for the other side of the switches, and an optional LiPo in the battery connector.](../docs/feather-pinout.svg)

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
4. Open `RoomSensorFeather.ino` and choose the board **Adafruit Feather nRF52840 Sense** and its port.
5. Click **Upload**.

Bluetooth and microphone support come with the board package. The sketch detects which of the two motion chips Adafruit has used on this board.

## Check that it works

Open the Serial Monitor at 115200 baud. After 10 seconds you should see a line like this, then another every 10 seconds:

```
room 1  temp F 74.8  humidity 38.2  hPa 1013.2  light 812  sound avg 42.0 peak 61.0  vibration g 0.004  motion no  battery 3.91 V
```

The temperature reads a few degrees high because the board warms its own sensor. The Core2 corrects for that; see [Calibrating a room](../RoomMonitorCore2/README.md#calibrating-a-room).

## Troubleshooting

| Problem | Try this |
| --- | --- |
| Upload fails or there's no port | Double-press the reset button, then choose the port again. Try another USB cable. |
| The red light blinks quickly | A sensor didn't start. The Serial Monitor says which one. |
| "Sensor read failed" | The board stops broadcasting until readings work again. Unplug it, including the battery, and restart it. |
| Temperature is much too high | Is the battery charging? See [Battery](#battery-optional). |
| Motion appears at random | Set `PIR_PIN` to `-1` if there is no PIR sensor. If there is one, try the **S** jumper setting. |
| Wrong room number | Check that each switch connects its pin to GND when it is on. |

## Privacy

The microphone is used only to measure loudness. No audio is stored or sent.
