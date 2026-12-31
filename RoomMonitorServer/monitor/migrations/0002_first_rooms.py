"""Adds the four rooms from the Core2's config.h. Change them on the admin page."""
from django.db import migrations

ROOMS = [
    ("Living room", "diy/main/living"),
    ("Bedroom", "diy/upper/bedroom"),
    ("Back Door", "diy/main/outdoor"),
    ("Garage", "diy/main/garage"),
]


def add_rooms(apps, schema_editor):
    Room = apps.get_model("monitor", "Room")
    for order, (name, topic) in enumerate(ROOMS):
        Room.objects.create(name=name, topic=topic, order=order)


class Migration(migrations.Migration):
    dependencies = [("monitor", "0001_initial")]
    operations = [migrations.RunPython(add_rooms, migrations.RunPython.noop)]
