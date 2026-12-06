#ifndef MQTT_UTILS_H
#define MQTT_UTILS_H

#include <WiFi.h>
#include <PubSubClient.h>

extern WiFiClient espClient;
extern PubSubClient client;

void initMqtt();
bool reconnect();
void sendMessage(String& payload);
bool sendWateringCompletion(int64_t presetId, const String& triggerType);

#endif