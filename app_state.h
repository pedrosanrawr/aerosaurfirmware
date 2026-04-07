#pragma once

#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Adafruit_PM25AQI.h>
#include <Preferences.h>
#include <BLEServer.h>

struct AppState {
  unsigned long lastTelemetryMs;
  int stepIndex;
  int lastStableBtn;
  int lastReadBtn;
  unsigned long lastChangeMs;
  bool credsReceived;
  bool setupMode;
  bool devicePower;
};

extern String DEVICE_ID;
extern String TELEMETRY_TOPIC;
extern String CMD_TOPIC;
extern String ACK_TOPIC;

extern WiFiClientSecure net;
extern PubSubClient client;
extern DHT dht;
extern Adafruit_PM25AQI pms;
extern Preferences prefs;
extern BLECharacteristic* ackChar;
extern AppState state;
