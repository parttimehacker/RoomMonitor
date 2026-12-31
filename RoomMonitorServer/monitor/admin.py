from datetime import timedelta

from django.contrib import admin
from django.db.models import Max, Min
from django.utils import timezone

from .models import Event, Reading, Room


@admin.register(Room)
class RoomAdmin(admin.ModelAdmin):
    list_display = ["name", "topic", "order", "online", "dim_from", "bright_from"]
    readonly_fields = ["light_now", "light_last_day"]

    @admin.display(description="Light count now")
    def light_now(self, room):
        reading = room.latest() if room.pk else None
        return "-" if reading is None or reading.light is None else f"{reading.light:.0f}"

    @admin.display(description="Light count, last 24 hours")
    def light_last_day(self, room):
        if not room.pk:
            return "-"
        since = timezone.now() - timedelta(days=1)
        seen = room.readings.filter(time__gte=since).aggregate(low=Min("light"), high=Max("light"))
        return "-" if seen["low"] is None else f"{seen['low']:.0f} to {seen['high']:.0f}"


@admin.register(Reading)
class ReadingAdmin(admin.ModelAdmin):
    list_display = ["time", "room", "temperature", "humidity", "pressure", "battery"]
    list_filter = ["room", "time"]
    show_full_result_count = False


@admin.register(Event)
class EventAdmin(admin.ModelAdmin):
    list_display = ["time", "room", "kind", "on"]
    list_filter = ["room", "kind", "time"]
    show_full_result_count = False
