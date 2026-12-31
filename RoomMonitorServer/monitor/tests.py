from datetime import timedelta

from django.contrib.auth.models import User
from django.core.exceptions import ValidationError
from django.test import TestCase
from django.utils import timezone

from .activity import recent_activity
from .collector import Collector
from .models import Event, Reading, Room
from .weather import dew_point, moisture


class CollectorTests(TestCase):
    def setUp(self):
        self.collector = Collector()
        self.collector.load_rooms()
        self.now = timezone.now()
        self.bedroom = Room.objects.get(topic="diy/upper/bedroom")

    def send(self, name, value, seconds=0, retained=False, room="diy/upper/bedroom"):
        time = self.now + timedelta(seconds=seconds)
        self.collector.handle(f"{room}/{name}", value.encode(), retained, time)
        self.collector.flush(time)

    def test_one_set_of_values_becomes_one_row(self):
        self.send("temperature", "71.4")
        self.send("soundPeak", "61.0", 1)
        self.assertEqual(Reading.objects.count(), 0)
        self.collector.flush(self.now + timedelta(seconds=4))
        row = Reading.objects.get()
        self.assertEqual((row.room, row.temperature, row.sound_peak, row.battery),
                         (self.bedroom, 71.4, 61.0, None))

    def test_next_set_starts_a_new_row(self):
        self.send("temperature", "71.4")
        self.send("temperature", "71.5", 1)
        self.collector.flush(self.now, everything=True)
        self.assertEqual(Reading.objects.count(), 2)

    def test_retained_values_are_not_saved_again(self):
        self.send("temperature", "71.4", retained=True)
        self.send("motion", "1", retained=True)
        self.collector.flush(self.now, everything=True)
        self.bedroom.refresh_from_db()
        self.assertEqual(Reading.objects.count() + Event.objects.count(), 0)
        self.assertTrue(self.bedroom.motion)
        self.assertIsNone(self.bedroom.motion_seen)

    def test_only_changes_become_events(self):
        for value in ("0", "1", "1", "0"):
            self.send("motion", value)
        self.send("status", "online")
        self.assertEqual(Event.objects.filter(kind="motion").count(), 3)
        self.assertEqual(Event.objects.filter(kind="status").count(), 1)

    def test_bad_messages_are_ignored(self):
        with self.assertLogs("monitor.collector", "WARNING"):
            for value in ("", "nan", "warm", "\x00"):
                self.send("temperature", value)
            self.send("motion", "maybe")
        self.send("temperature", "70", room="diy/upper/guest")
        self.collector.flush(self.now, everything=True)
        self.assertEqual(Reading.objects.count() + Event.objects.count(), 0)


class DewPointTests(TestCase):
    def test_known_values(self):
        for temperature, humidity, expected in ((70, 45, 47.6), (77, 50, 57.0), (32, 100, 32.0)):
            self.assertAlmostEqual(dew_point(temperature, humidity), expected, delta=0.3)

    def test_missing_or_impossible_values(self):
        self.assertAlmostEqual(moisture(68, 50), 8.65, delta=0.1)
        for values in ((None, 45), (70, None), (70, 0), (70, 101)):
            self.assertIsNone(dew_point(*values))


class LightTests(TestCase):
    def test_levels(self):
        room = Room(dim_from=30, bright_from=1000)
        levels = [room.light_level(count) for count in (None, 0, 29, 30, 999, 1000, 4000)]
        self.assertEqual(levels, [None, "dark", "dark", "dim", "dim", "bright", "bright"])

    def test_limits_must_be_in_order(self):
        room = Room(name="Test", topic="diy/test", dim_from=200, bright_from=200)
        with self.assertRaises(ValidationError):
            room.full_clean()


class PageTests(TestCase):
    def setUp(self):
        self.room = Room.objects.get(topic="diy/main/living")
        self.now = timezone.now()

    def add(self, minutes, temperature, light=3910):
        Reading.objects.create(room=self.room, time=self.now - timedelta(minutes=minutes),
                               temperature=temperature, humidity=45, light=light)

    def test_pages_work_with_no_data(self):
        self.assertContains(self.client.get("/"), "Waiting for data", count=4)
        self.assertContains(self.client.get(f"/rooms/{self.room.pk}/"), "Waiting for data")
        self.assertEqual(self.client.get(f"/rooms/{self.room.pk}/history.json").json()["days"], [])

    def test_current_reading(self):
        self.add(1, 71.4)
        self.assertContains(self.client.get("/"), "71.4°")
        self.assertNotContains(self.client.get("/"), "No data for")
        self.assertContains(self.client.get("/"), "Dew point 49°")
        self.assertContains(self.client.get("/"), "Bright")

    def test_admin_shows_light_range(self):
        self.add(60, 70, light=5)
        self.add(1, 70)
        self.client.force_login(User.objects.create_superuser("test"))
        page = self.client.get(f"/admin/monitor/room/{self.room.pk}/change/")
        self.assertContains(page, "5 to 3910")
        self.assertEqual(self.client.get("/admin/monitor/room/add/").status_code, 200)

    def test_old_reading_is_marked(self):
        self.add(12, 71.4)
        self.assertContains(self.client.get("/"), "No data for")
        self.assertNotContains(self.client.get("/"), "Bright")

    def test_history_has_gaps(self):
        self.add(300, 60)
        self.add(1, 70)
        for name, length in (("day", 289), ("week", 337), ("month", 361)):
            data = self.client.get(f"/rooms/{self.room.pk}/history.json?range={name}").json()
            self.assertEqual(len(data["times"]), len(data["series"]["temperature"][0]["values"]))
            self.assertAlmostEqual(len(data["times"]), length, delta=1)
        data = self.client.get(f"/rooms/{self.room.pk}/history.json").json()
        line = data["series"]["temperature"][0]["values"]
        self.assertEqual([v for v in line if v is not None], [60, 70])
        self.assertEqual((min(day["low"] for day in data["days"]), data["days"][0]["high"]), (60, 70))

    def test_analytics(self):
        self.assertContains(self.client.get("/analytics/"), "Waiting for data", count=4)
        self.add(1, 70)
        self.assertContains(self.client.get("/analytics/"), "47.7°")
        data = self.client.get("/analytics/history.json?range=week").json()
        self.assertEqual(sorted(data["series"]), ["dew_point", "humidity", "sound"])
        self.assertEqual([line["name"] for line in data["series"]["sound"]],
                         ["Living room", "Bedroom", "Back Door", "Garage"])


class SecurityTests(TestCase):
    def setUp(self):
        self.room = Room.objects.get(topic="diy/main/living")
        self.now = timezone.now()

    def event(self, minutes, on, kind="motion"):
        Event.objects.create(room=self.room, time=self.now - timedelta(minutes=minutes), kind=kind, on=on)

    def test_page_with_no_data(self):
        page = self.client.get("/security/")
        self.assertContains(page, "Waiting for data", count=4)
        self.assertContains(page, "Nothing yet")

    def test_close_motion_is_one_visit(self):
        for minutes, on in ((60, True), (58, False), (55, True), (50, False), (30, True), (29, False)):
            self.event(minutes, on)
        self.event(10, False, "status")
        found = recent_activity(self.now - timedelta(days=1))
        self.assertEqual([entry["kind"] for entry in found], ["status", "motion", "motion"])
        self.assertEqual(found[2]["end"], self.now - timedelta(minutes=50))
        self.assertContains(self.client.get("/security/"), "sensor stopped reporting")

    def test_motion_still_going(self):
        Room.objects.filter(pk=self.room.pk).update(motion=True)
        self.event(3, True)
        self.assertTrue(recent_activity(self.now - timedelta(days=1))[0]["active"])

    def test_loud_is_compared_with_the_room_itself(self):
        def add(minutes, sound):
            Reading.objects.create(room=self.room, time=self.now - timedelta(minutes=minutes), sound=sound)

        add(1, 35)
        self.assertContains(self.client.get("/security/"), "Learning")
        for minutes in range(2, 90):
            add(minutes, 20)
        self.assertContains(self.client.get("/security/"), "Loud")
        add(0, 25)
        self.assertContains(self.client.get("/security/"), "Normal")
