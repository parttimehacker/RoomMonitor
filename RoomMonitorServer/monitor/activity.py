"""What the Security page shows, worked out from saved events and readings."""
from datetime import timedelta
from statistics import median

from .models import Event, Reading

# Motion that stops and starts again within this time is one visit.
SAME_VISIT = timedelta(minutes=5)
# A room is loud when it is this far above its own usual level.
LOUD_ABOVE = 10
# Wait for this many readings before saying what is usual.
ENOUGH_READINGS = 60


def recent_activity(since):
    """Visits and sensor changes, newest first."""
    entries = []
    visits = {}     # room id -> its latest visit
    for event in Event.objects.filter(time__gte=since).order_by("time").select_related("room"):
        if event.kind == Event.STATUS:
            entries.append({"room": event.room, "start": event.time, "online": event.on, "kind": "status"})
            continue
        visit = visits.get(event.room_id)
        if event.on:
            if visit is None or event.time - visit["end"] > SAME_VISIT:
                visit = {"room": event.room, "start": event.time, "kind": "motion"}
                visits[event.room_id] = visit
                entries.append(visit)
            visit["end"] = event.time
            visit["active"] = bool(event.room.motion)
        elif visit is not None:
            visit["end"] = event.time
            visit["active"] = False
    return sorted(entries, key=lambda entry: entry["start"], reverse=True)


def usual_sound(since):
    """Room id -> its middle sound level. Rooms with too little data are left out."""
    levels = {}
    readings = Reading.objects.filter(time__gte=since, sound__isnull=False)
    for room_id, sound in readings.values_list("room", "sound"):
        levels.setdefault(room_id, []).append(sound)
    return {
        room_id: median(sounds) for room_id, sounds in levels.items() if len(sounds) >= ENOUGH_READINGS
    }
