from datetime import timedelta

from django.core.exceptions import ValidationError
from django.core.validators import RegexValidator
from django.db import models
from django.utils import timezone

from .weather import dew_point, moisture

# Readings normally arrive once a minute.
STALE_AFTER = timedelta(minutes=5)


class Room(models.Model):
    name = models.CharField(max_length=40)
    topic = models.CharField(
        max_length=100,
        unique=True,
        validators=[RegexValidator(r"^[^+#/]+(/[^+#/]+)*$", "Use a plain topic like diy/main/living.")],
        help_text="MQTT location, the same as in the Core2's config.h, such as diy/main/living",
    )
    order = models.PositiveSmallIntegerField(default=0, help_text="Position on the page")

    # Raw sensor counts. The Nano reads about five times higher than the Feather.
    dim_from = models.PositiveIntegerField(
        "dim from", default=30, help_text="Light count. Below this is Dark. Try 30 for a Nano, 6 for a Feather."
    )
    bright_from = models.PositiveIntegerField(
        "bright from", default=1000, help_text="Light count. Try 1000 for a Nano, 200 for a Feather."
    )

    # Kept up to date by the collector. Empty means not known yet.
    online = models.BooleanField(null=True, editable=False)
    motion = models.BooleanField(null=True, editable=False)
    motion_seen = models.DateTimeField(null=True, editable=False)

    class Meta:
        ordering = ["order", "name"]

    def __str__(self):
        return self.name

    def clean(self):
        if None not in (self.dim_from, self.bright_from) and self.dim_from >= self.bright_from:
            raise ValidationError({"bright_from": "This must be higher than Dim from."})

    def light_level(self, light):
        """dark, dim or bright, or None if not known."""
        if light is None:
            return None
        return "bright" if light >= self.bright_from else "dim" if light >= self.dim_from else "dark"

    def latest(self):
        return self.readings.order_by("-time").first()


class Reading(models.Model):
    """One room's values at one time, normally one row a minute."""

    room = models.ForeignKey(Room, on_delete=models.CASCADE, related_name="readings")
    time = models.DateTimeField()
    temperature = models.FloatField(null=True, help_text="F")
    humidity = models.FloatField(null=True, help_text="%")
    pressure = models.FloatField(null=True, help_text="kPa")
    light = models.FloatField(null=True, help_text="raw count")
    sound = models.FloatField(null=True, help_text="relative dB")
    sound_peak = models.FloatField(null=True, help_text="relative dB")
    vibration = models.FloatField(null=True, help_text="g")
    battery = models.FloatField(null=True, help_text="V")

    class Meta:
        indexes = [models.Index(fields=["room", "time"])]

    def __str__(self):
        return f"{self.room} {timezone.localtime(self.time):%Y-%m-%d %H:%M}"

    @property
    def dew_point(self):
        return dew_point(self.temperature, self.humidity)

    @property
    def moisture(self):
        return moisture(self.temperature, self.humidity)

    @property
    def stale(self):
        return timezone.now() - self.time > STALE_AFTER


class Event(models.Model):
    """A change in motion, or a sensor going online or offline."""

    MOTION, STATUS = "motion", "status"

    room = models.ForeignKey(Room, on_delete=models.CASCADE, related_name="events")
    time = models.DateTimeField()
    kind = models.CharField(max_length=10, choices=[(MOTION, "Motion"), (STATUS, "Status")])
    on = models.BooleanField(help_text="Motion seen, or online")

    class Meta:
        indexes = [models.Index(fields=["room", "time"])]
        ordering = ["-time"]

    def __str__(self):
        return f"{self.room} {self.kind} {'on' if self.on else 'off'}"
