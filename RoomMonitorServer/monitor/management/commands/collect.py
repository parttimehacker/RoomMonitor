"""Listens to the MQTT broker and saves what it hears. Runs until stopped."""
import logging
import queue
import signal
import time

import paho.mqtt.client as mqtt
from django.conf import settings
from django.core.management.base import BaseCommand
from django.db import DatabaseError
from django.utils import timezone

from monitor.collector import Collector

log = logging.getLogger("collect")
RELOAD_ROOMS_S = 60


class Command(BaseCommand):
    help = "Save room readings from the MQTT broker"

    def handle(self, *args, **options):
        logging.basicConfig(level=logging.INFO, format="%(levelname)s %(message)s")
        self.running = True
        for name in (signal.SIGTERM, signal.SIGINT):
            signal.signal(name, self.stop)

        # paho runs its own thread, which only fills this queue. All
        # database work happens here, in one place.
        messages = queue.Queue(maxsize=10000)
        collector = Collector()
        collector.load_rooms()
        subscribed = collector.topics()

        def on_connect(client, userdata, flags, reason, properties):
            if reason.is_failure:
                log.error("The broker refused the connection: %s", reason)
                return
            log.info("Connected to %s, listening to %d rooms", settings.MQTT_HOST, len(subscribed))
            for topic in subscribed:
                client.subscribe(topic, qos=1)

        def on_disconnect(client, userdata, flags, reason, properties):
            if self.running:
                log.warning("Lost the broker (%s), trying again", reason)

        def on_connect_fail(client, userdata):
            log.warning("Can't reach %s, trying again", settings.MQTT_HOST)

        def on_message(client, userdata, message):
            try:
                messages.put_nowait((message.topic, message.payload, message.retain, timezone.now()))
            except queue.Full:
                pass

        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
        client.on_connect = on_connect
        client.on_disconnect = on_disconnect
        client.on_connect_fail = on_connect_fail
        client.on_message = on_message
        client.reconnect_delay_set(1, 60)
        client.connect_async(settings.MQTT_HOST, settings.MQTT_PORT, keepalive=60)
        client.loop_start()

        loaded = time.monotonic()
        while self.running:
            try:
                try:
                    collector.handle(*messages.get(timeout=1))
                except queue.Empty:
                    pass
                collector.flush(timezone.now())

                if time.monotonic() - loaded >= RELOAD_ROOMS_S:
                    loaded = time.monotonic()
                    collector.load_rooms()
                    topics = collector.topics()
                    for topic in topics - subscribed:
                        client.subscribe(topic, qos=1)
                    for topic in subscribed - topics:
                        client.unsubscribe(topic)
                    subscribed = topics
            except DatabaseError as error:
                log.error("Database problem, carrying on: %s", error)

        client.disconnect()
        client.loop_stop()
        collector.flush(timezone.now(), everything=True)
        log.info("Stopped")

    def stop(self, *args):
        self.running = False
