// Wi-Fi and MQTT. Runs on its own task, so a slow network never stalls the
// screen. Without a Wi-Fi name in secrets.h, none of this starts.
#pragma once
#include <WiFi.h>
#include <mqtt_client.h>

#include <atomic>

#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
constexpr char WIFI_NAME[] = "";
constexpr char WIFI_PASSWORD[] = "";
#endif

namespace net {

struct Message {
  char topic[64];
  char value[16];
};

inline QueueHandle_t queue = nullptr;
inline esp_mqtt_client_handle_t client = nullptr;
inline std::atomic<bool> up{false};
inline std::atomic<uint32_t> connects{0};

inline bool enabled() { return WIFI_NAME[0] != '\0'; }
inline bool connected() { return up; }
inline uint32_t connectCount() { return connects; }   // goes up on each connection

// Never waits. Returns false if the message was dropped.
inline bool send(const char* topic, const char* value) {
  Message m;
  strlcpy(m.topic, topic, sizeof(m.topic));
  strlcpy(m.value, value, sizeof(m.value));
  return queue && xQueueSend(queue, &m, 0) == pdTRUE;
}

inline void onMqtt(void*, esp_event_base_t, int32_t id, void*) {
  if (id == MQTT_EVENT_CONNECTED) {
    esp_mqtt_client_publish(client, MQTT_STATUS_TOPIC, "online", 0, 1, 1);
    connects++;
    up = true;
    Serial.println("MQTT connected");
  } else if (id == MQTT_EVENT_DISCONNECTED) {
    if (up) Serial.println("MQTT disconnected");
    up = false;
  }
}

inline void task(void*) {
  constexpr uint32_t WIFI_RETRY_MS = 30 * 1000;
  WiFi.persistent(false);
  WiFi.setHostname("roommonitor");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  uint32_t lastTry = millis();
  bool started = false;

  while (true) {
    Message m;
    if (xQueueReceive(queue, &m, pdMS_TO_TICKS(1000)) == pdTRUE && up) {
      esp_mqtt_client_publish(client, m.topic, m.value, 0, 0, 1);   // 1 = retained
    }
    if (WiFi.status() == WL_CONNECTED) {
      lastTry = millis();
      if (!started) {
        started = true;
        Serial.printf("Wi-Fi connected, address %s\n", WiFi.localIP().toString().c_str());
        esp_mqtt_client_start(client);     // reconnects by itself from here on
      }
    } else if (millis() - lastTry >= WIFI_RETRY_MS) {
      lastTry = millis();
      Serial.println("Wi-Fi not connected, trying again");
      WiFi.disconnect();
      WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
    }
  }
}

inline void begin() {
  if (!enabled()) {
    Serial.println("No Wi-Fi name in secrets.h, so MQTT is off");
    return;
  }
  esp_mqtt_client_config_t config = {};
  config.broker.address.hostname = MQTT_HOST;
  config.broker.address.port = MQTT_PORT;
  config.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
  config.session.last_will.topic = MQTT_STATUS_TOPIC;   // sent by the broker if we vanish
  config.session.last_will.msg = "offline";
  config.session.last_will.qos = 1;
  config.session.last_will.retain = 1;
  config.session.keepalive = 30;
  client = esp_mqtt_client_init(&config);
  queue = xQueueCreate(64, sizeof(Message));
  if (!client || !queue) {
    Serial.println("Not enough memory for MQTT");
    return;
  }
  esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onMqtt, nullptr);
  xTaskCreate(task, "net", 6144, nullptr, 1, nullptr);
}

}  // namespace net
