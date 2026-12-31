from datetime import timedelta

from django.db.models import Avg, F, Func, IntegerField, Max, Min
from django.db.models.functions import TruncDate
from django.http import JsonResponse
from django.shortcuts import get_object_or_404, render
from django.utils import timezone
from django.views.decorators.http import require_safe

from .activity import LOUD_ABOVE, recent_activity, usual_sound
from .models import Reading, Room
from .weather import dew_point

DAY = timedelta(days=1)

# Range name -> (how far back, seconds per point on the graph)
RANGES = {
    "day": (DAY, 5 * 60),
    "week": (timedelta(days=7), 30 * 60),
    "month": (timedelta(days=30), 2 * 60 * 60),
}
FIELDS = ["temperature", "humidity", "pressure", "light", "sound"]


class Epoch(Func):
    """A saved time as whole seconds, for grouping. SQLite only."""

    template = "CAST(strftime('%%%%s', %(expressions)s) AS INTEGER)"
    output_field = IntegerField()


def describe(room):
    """Attach what the pages need to show how the room is now."""
    room.reading = room.latest()
    room.quiet = room.online is False or (room.reading is not None and room.reading.stale)
    room.light = None if room.reading is None or room.quiet else room.light_level(room.reading.light)
    room.moving = bool(room.motion) and room.reading is not None and not room.quiet
    return room


def all_rooms():
    return [describe(room) for room in Room.objects.all()]


@require_safe
def home(request):
    # Each page asks for just its changing part when it refreshes itself.
    template = "monitor/tiles.html" if "part" in request.GET else "monitor/home.html"
    return render(request, template, {"rooms": all_rooms()})


@require_safe
def room(request, pk):
    found = describe(get_object_or_404(Room, pk=pk))
    template = "monitor/now.html" if "part" in request.GET else "monitor/room.html"
    return render(request, template, {"room": found})


@require_safe
def security(request):
    since = timezone.now() - DAY
    rooms = all_rooms()
    usual = usual_sound(since)
    for found in rooms:
        found.sound = None
        if found.pk in usual and not found.quiet and found.reading.sound is not None:
            found.sound = "Loud" if found.reading.sound >= usual[found.pk] + LOUD_ABOVE else "Normal"
    context = {"rooms": rooms, "activity": recent_activity(since)[:40], "today": timezone.localdate()}
    template = "monitor/security_now.html" if "part" in request.GET else "monitor/security.html"
    return render(request, template, context)


@require_safe
def analytics(request):
    template = "monitor/analytics_now.html" if "part" in request.GET else "monitor/analytics.html"
    return render(request, template, {"rooms": all_rooms()})


def graph_data(request, rooms, names):
    """Average each room's values over each step of the chosen range."""
    length, step = RANGES.get(request.GET.get("range"), RANGES["day"])
    end = timezone.now()
    start = end - length
    rows = (
        Reading.objects.filter(room__in=rooms, time__gte=start, time__lte=end)
        .annotate(point=Epoch(F("time")) / step * step)
        .values("room", "point")
        .annotate(**{f"mean_{field}": Avg(field) for field in FIELDS})
    )
    found = {}
    for row in rows:
        values = {field: row[f"mean_{field}"] for field in FIELDS}
        values["dew_point"] = dew_point(values["temperature"], values["humidity"])
        found[row["room"], row["point"]] = values

    # Every step has an entry, so gaps in the data show as gaps in the graph.
    first = int(start.timestamp()) // step * step
    times = list(range(first, int(end.timestamp()) + 1, step))

    def series(room, name):
        values = [found.get((room.pk, time), {}).get(name) for time in times]
        return [None if value is None else round(value, 2) for value in values]

    data = {
        "times": times,
        "series": {
            name: [{"name": room.name, "values": series(room, name)} for room in rooms] for name in names
        },
    }
    return data, start


@require_safe
def room_history(request, pk):
    found = get_object_or_404(Room, pk=pk)
    data, start = graph_data(request, [found], [*FIELDS, "dew_point"])
    days = (
        Reading.objects.filter(room=found, time__gte=start, temperature__isnull=False)
        .annotate(date=TruncDate("time"))
        .values("date")
        .annotate(
            low=Min("temperature"),
            high=Max("temperature"),
            average=Avg("temperature"),
            damp=Avg("humidity"),
        )
        .order_by("-date")
    )
    data["days"] = [
        {
            "date": f"{day['date']:%a %b} {day['date'].day}",
            "low": day["low"],
            "high": day["high"],
            "average": day["average"],
            "humidity": day["damp"],
        }
        for day in days
    ]
    return JsonResponse(data)


@require_safe
def analytics_history(request):
    data, _ = graph_data(request, list(Room.objects.all()), ["dew_point", "humidity", "sound"])
    return JsonResponse(data)
