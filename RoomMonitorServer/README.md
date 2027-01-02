# RoomMonitorServer

A Raspberry Pi server that saves every room's readings and shows them on a web page. It gets them from the MQTT broker, where [RoomMonitorCore2](../RoomMonitorCore2) sends them. It uses Django and Apache.

See the [main README](../README.md) for how the whole project fits together.

![The Analytics page on a computer, comparing the rooms' dew point and humidity, beside the main page and the Security page on a phone.](../docs/server-screens.png)

*Sample readings.*

## What you need

- A Raspberry Pi that stays on. This guide uses a Raspberry Pi 4 with the desktop version of Raspberry Pi OS (Bookworm or later), named `sensorsuite`.
- An MQTT broker, such as Mosquitto, on this Pi or another one. This guide uses `alpha.local`. It must accept connections from other computers without a username or password.
- RoomMonitorCore2 with [Wi-Fi and MQTT](../RoomMonitorCore2/README.md#wi-fi-and-mqtt) set up.

## Install

1. In Raspberry Pi Imager, set the hostname to `sensorsuite` before writing the card. On a Pi that is already running, use `sudo raspi-config`, under **System Options > Hostname**, then restart it.
2. In a terminal on the Pi, make sure it can reach the broker:

   ```
   ping -c 3 alpha.local
   ```

3. As your normal user, run:

   ```
   git clone https://github.com/parttimehacker/RoomMonitor.git
   cd RoomMonitor/RoomMonitorServer
   bash install.sh
   ```

4. Open `http://sensorsuite.local` from any computer or phone on your network, or `http://localhost` on the Pi itself.

The installer adds Apache if it isn't there, asking for your password when it needs it. It turns off Apache's "It works!" page and uses port 80, so it is meant for a Pi that isn't already hosting another website.

If your broker isn't `alpha.local`, change `MQTT_HOST` in `.env` and run `bash install.sh` again.

To use the admin page, at `http://sensorsuite.local/admin/`, create a login:

```
venv/bin/python manage.py createsuperuser
```

## Check that it works

```
journalctl -u roommonitor-collector -f
```

You should see `Connected to alpha.local, listening to 4 rooms`. Readings come once a minute, so each room should appear on the page within about a minute.

## Using it

- The main page shows every room and refreshes itself every 15 seconds.
- Each tile shows the temperature, humidity, dew point, motion and whether the room is **Dark**, **Dim** or **Bright**.
- Select a room for its current values, graphs for the last day, week or month, and the daily low, high and average temperature.
- **Security** shows motion, light and sound in every room now, and a list of the last 24 hours: when motion started and stopped, and when a sensor stopped reporting. Motion that pauses for less than 5 minutes counts as one visit.
- **Analytics** compares the rooms: dew point, humidity, moisture in the air, and sound.
- A gap in a graph means nothing was received at that time.
- A room with no reading for 5 minutes is marked "No data for ...". So is one whose sensor the Core2 reports as offline.
- On an iPhone, open the page in Safari and use **Share > Add to Home Screen**.

## Rooms

The four rooms from the Core2's `config.h` are already set up. To rename one or add another, use **Rooms** on the admin page. The topic must match the one in `config.h`. The collector picks up changes within a minute.

## Dew point

Dew point is the temperature at which the air in a room would start to form condensation. It is worked out from temperature and humidity, so it covers all your saved readings, old ones included. Any surface colder than a room's dew point, such as a window on a cold night, will collect moisture.

It is the fairest way to compare rooms, because it shows how much moisture is in the air no matter how warm the room is.

Analytics also shows moisture as grams of water in each cubic meter of air.

## Sound levels

Sound is a relative number, so rooms can't be compared exactly, especially between a Nano and a Feather. **Loud** on the Security page means at least 10 dB above that room's own middle level for the last 24 hours. It says **Learning** until there is about an hour of readings.

## Light levels

Each room has its own limits, on its admin page under **Dim from** and **Bright from**. Good starting points for both the Nano and the Feather are **60** and **2000**.

These are for sensor sketches from version 1.4 on. Older versions used a different scale: 30 and 1000 for a Nano, 6 and 200 for a Feather. After you update a sensor, change its room's limits too. Its light graph will show a jump at that point.

The same page shows the room's light count now and its range over the last 24 hours. To adjust a room, note its count with the lights off, then with a lamp on, and set the limits between them.

## Settings

These are in `.env`, which the installer creates. Git ignores it. Run `bash install.sh` after changing anything.

| Setting | Meaning |
| --- | --- |
| `MQTT_HOST`, `MQTT_PORT` | Your broker |
| `TIME_ZONE` | For example `America/Los_Angeles` |
| `ALLOWED_HOSTS` | Names and addresses the page can be opened with. Add to this if you see "Bad Request (400)", for example after renaming the Pi. |
| `STATIC_ROOT` | Where Apache finds the page's styles and scripts |
| `SECRET_KEY` | Created for you. Keep it private. |

## Update

```
git pull
bash install.sh
```

Your readings and settings are kept.

## Your data

Everything is in one file, `data/roommonitor.sqlite3`. Four rooms use roughly 300 MB a year. Nothing is ever deleted automatically. To make a backup while it is running:

```
venv/bin/python -c "import sqlite3; sqlite3.connect('data/roommonitor.sqlite3').backup(sqlite3.connect('backup.sqlite3'))"
```

## Security

This is meant for a home network. Anyone on the network can see the readings, and only the admin page needs a login. That includes the Security page, which shows when people were moving around. The connection isn't encrypted, so don't open it to the internet.

## Troubleshooting

| Problem | Try this |
| --- | --- |
| The page won't open | Run `systemctl status apache2`. If `sensorsuite.local` isn't found, try the Pi's IP address. |
| "Internal Server Error" | `sudo tail /var/log/apache2/roommonitor-error.log` |
| Every room says "Waiting for data" | Check the collector's log with the `journalctl` command above. |
| The log says it can't reach the broker | Check `MQTT_HOST` in `.env`. Try the broker's IP address. |
| It connects, but no readings arrive | Is **MQTT** gray on the Core2? Amber means it isn't connected. |
| One room has no data | Check that its topic on the admin page matches `config.h`. |
| "Bad Request (400)" | Add the name or address you used to `ALLOWED_HOSTS`. |

## How it runs

- **Apache** serves the web page and passes requests to Django through mod_wsgi. Its settings are in `/etc/apache2/sites-available/roommonitor.conf`.
- **The collector** is a separate service, `roommonitor-collector`. It keeps saving readings even if Apache is stopped.
- Both start with the Pi. Django and the collector run as your user, so they can share the database.

`install.sh` rewrites the Apache settings each time it runs, so make lasting changes there.

## Where things are in the code

| File | What it does |
| --- | --- |
| `monitor/management/commands/collect.py` | Connects to the broker |
| `monitor/collector.py` | Turns messages into database rows |
| `monitor/models.py` | Rooms, readings and events (motion and status changes) |
| `monitor/weather.py` | The dew point and moisture formulas |
| `monitor/activity.py` | Visits and loud rooms, for the Security page |
| `monitor/views.py` | The pages, and the data for the graphs |
| `monitor/static/monitor/graphs.js` | Draws the graphs |

To run the tests: `DEBUG=1 venv/bin/python manage.py test`
