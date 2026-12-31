from collections import defaultdict
from datetime import timedelta

from django.http import JsonResponse
from django.shortcuts import get_object_or_404, render
from django.utils import timezone
from django.views.decorators.http import require_safe

from .models import Reading, Room
from .weather import dew_point

# Range name -> (how far back, seconds per point on the graph)
RANGES = {
    "day": (timedelta(days=1), 5 * 60),
    "week": (timedelta(days=7), 30 * 60),
    "month": (timedelta(days=30), 2 * 60 * 60),
}
FIELDS = ["temperature", "humidity", "pressure", "light", "sound"]
GRAPHS = [*FIELDS, "dew_point"]


def describe(room):
    """Attach what the page needs to show how the room is now."""
    room.reading = room.latest()
    room.quiet = room.online is False or (room.reading is not None and room.reading.stale)
    room.light = None if room.reading is None or room.quiet else room.light_level(room.reading.light)
    room.moving = bool(room.motion) and room.reading is not None and not room.quiet
    return room


@require_safe
def home(request):
    rooms = [describe(room) for room in Room.objects.all()]
    # The page asks for just the tiles when it refreshes itself.
    template = "monitor/tiles.html" if "tiles" in request.GET else "monitor/home.html"
    return render(request, template, {"rooms": rooms})


@require_safe
def room(request, pk):
    found = describe(get_object_or_404(Room, pk=pk))
    template = "monitor/now.html" if "now" in request.GET else "monitor/room.html"
    return render(request, template, {"room": found})


@require_safe
def history(request, pk):
    found = get_object_or_404(Room, pk=pk)
    length, step = RANGES.get(request.GET.get("range"), RANGES["day"])
    end = timezone.now()
    start = end - length

    points = defaultdict(lambda: defaultdict(list))
    days = defaultdict(list)
    rows = (
        Reading.objects.filter(room=found, time__gte=start, time__lte=end)
        .order_by("time")
        .values_list("time", *FIELDS)
    )
    for time, *values in rows.iterator():
        values.append(dew_point(*values[:2]))
        point = int(time.timestamp()) // step * step
        for name, value in zip(GRAPHS, values):
            if value is not None:
                points[point][name].append(value)
        if values[0] is not None:
            days[timezone.localtime(time).date()].append(values[:2])

    def average(numbers):
        return round(sum(numbers) / len(numbers), 2) if numbers else None

    # Every step has an entry, so gaps in the data show as gaps in the graph.
    first = int(start.timestamp()) // step * step
    times = list(range(first, int(end.timestamp()) + 1, step))
    empty = {}
    return JsonResponse(
        {
            "times": times,
            "series": {
                name: [average(points.get(t, empty).get(name)) for t in times] for name in GRAPHS
            },
            "days": [
                {
                    "date": f"{date:%a %b} {date.day}",
                    "low": round(min(t for t, _ in pairs), 1),
                    "high": round(max(t for t, _ in pairs), 1),
                    "average": round(sum(t for t, _ in pairs) / len(pairs), 1),
                    "humidity": average([h for _, h in pairs if h is not None]),
                }
                for date, pairs in sorted(days.items(), reverse=True)
            ],
        }
    )
