"""Turns MQTT messages into database rows. No network code."""
import logging
import math
from datetime import timedelta

from .models import Event, Reading, Room

log = logging.getLogger(__name__)

# The last part of the topic -> the Reading field.
FIELDS = {
    "temperature": "temperature",
    "humidity": "humidity",
    "pressure": "pressure",
    "light": "light",
    "sound": "sound",
    "soundPeak": "sound_peak",
    "vibration": "vibration",
    "battery": "battery",
}
STATES = {
    Event.MOTION: {"1": True, "0": False},
    Event.STATUS: {"online": True, "offline": False},
}

# The Core2 sends a room's values as separate messages, one right after
# another. Wait this long after the first, then save them as one row.
GATHER = timedelta(seconds=3)


class Collector:
    def __init__(self):
        self.rooms = {}     # topic -> Room
        self.pending = {}   # room id -> (time of first value, {field: value})

    def load_rooms(self):
        """Read the rooms again, in case they were changed on the admin page."""
        self.rooms = {room.topic: room for room in Room.objects.all()}
        known = {room.pk for room in self.rooms.values()}
        self.pending = {pk: row for pk, row in self.pending.items() if pk in known}

    def topics(self):
        return {f"{topic}/+" for topic in self.rooms}

    def handle(self, topic, payload, retained, now):
        location, _, name = topic.rpartition("/")
        room = self.rooms.get(location)
        if room is None:
            return
        text = payload.decode("utf-8", "replace").strip()

        if name in STATES:
            state = STATES[name].get(text)
            if state is None:
                log.warning("Ignored %s: %r", topic, text)
            else:
                self.save_state(room, name, state, retained, now)
        elif name in FIELDS and not retained:
            # Retained values are repeats, and we can't tell how old they are.
            try:
                value = float(text)
            except ValueError:
                value = math.nan
            if math.isfinite(value):
                self.gather(room, FIELDS[name], value, now)
            else:
                log.warning("Ignored %s: %r", topic, text)

    def save_state(self, room, kind, state, retained, now):
        field = "motion" if kind == Event.MOTION else "online"
        if getattr(room, field) == state:
            return
        changes = {field: state}
        if kind == Event.MOTION and state and not retained:
            changes["motion_seen"] = now
        for name, value in changes.items():
            setattr(room, name, value)
        Room.objects.filter(pk=room.pk).update(**changes)
        if not retained:    # a retained change happened earlier, at an unknown time
            Event.objects.create(room=room, time=now, kind=kind, on=state)

    def gather(self, room, field, value, now):
        if field in self.pending.get(room.pk, (None, {}))[1]:
            self.save(room.pk)      # the same value again means a new set began
        self.pending.setdefault(room.pk, (now, {}))[1][field] = value

    def save(self, room_id):
        time, values = self.pending.pop(room_id)
        Reading.objects.create(room_id=room_id, time=time, **values)

    def flush(self, now, everything=False):
        """Save each room's values once they have had time to arrive."""
        for room_id, (time, _) in list(self.pending.items()):
            if everything or now - time >= GATHER:
                self.save(room_id)
