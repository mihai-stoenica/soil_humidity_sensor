#include "mqtt_utils.h"
#include "secrets.h"
#include "command_utils.h"
#include <ArduinoJson.h>

const char* mqtt_server = BASE_URL;

const char* user = DEVICE_API_KEY;
const char* pwd = DEVICE_SECRET;

PubSubClient client(espClient);

void callback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");

  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  Serial.println(message);

  handleCommand(message);
}

bool reconnect() {
  while (!client.connected()) {
    Serial.print("Attempting MQTT connection...");
    
    if (client.connect("Device-" DEVICE_API_KEY, user, pwd, "soil/device/" DEVICE_API_KEY "/status", 1, true, "offline")) {
      client.publish("soil/device/" DEVICE_API_KEY "/status", "online", true);
      Serial.println("connected");
      client.subscribe("soil/device/" DEVICE_API_KEY "/command", 1);
      return true;
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      return false;
    }
  }
  return false;
}

void sendMessage(String& payload) {
  client.publish("soil/device/" DEVICE_API_KEY "/telemetry", payload.c_str(), true);
}

bool sendWateringCompletion(int64_t presetId, const String& triggerType) {
  if (!client.connected()) {
    Serial.println("MQTT not connected; cannot publish watering completion.");
    return false;
  }

  JsonDocument ackDoc;
  ackDoc["presetId"] = presetId;
  ackDoc["triggerType"] = triggerType;

  char outBuf[128];
  serializeJson(ackDoc, outBuf, sizeof(outBuf));

  bool ok = client.publish("soil/device/" DEVICE_API_KEY "/watering", outBuf, false);
  client.loop();
  Serial.printf("Published watering completion (%s): %s\n", ok ? "ok" : "failed", outBuf);
  return ok;
}

void initMqtt() {
  espClient.setTimeout(2);
  client.setBufferSize(512);
  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);
}