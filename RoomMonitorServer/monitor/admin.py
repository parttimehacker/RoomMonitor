from django.contrib import admin

from .models import Event, Reading, Room


@admin.register(Room)
class RoomAdmin(admin.ModelAdmin):
    list_display = ["name", "topic", "order", "online"]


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
