#include <Arduino.h>

#include "app_config.h"
#include "app_state.h"
#include "fan_control.h"
#include "sensors.h"
#include "telemetry.h"

void setupTopics() {
  TELEMETRY_TOPIC = "devices/" + DEVICE_ID + "/readings";
  CMD_TOPIC = "devices/" + DEVICE_ID + "/cmd";
  ACK_TOPIC = "devices/" + DEVICE_ID + "/ack";
}

void publishTelemetryIfDue() {
  if (millis() - state.lastTelemetryMs <= AppConfig::TELEMETRY_INTERVAL_MS) {
    return;
  }

  state.lastTelemetryMs = millis();

  SensorSnapshot snapshot = readSensorSnapshot();

  char payload[384];
  snprintf(payload, sizeof(payload),
    "{"
      "\"deviceId\":\"%s\"," 
      "\"tempC\":%.2f,"
      "\"humidity\":%.2f,"
      "\"pm25\":%d,"
      "\"pm10\":%d,"
      "\"vocsPpm\":%d,"
      "\"harmfulGasDetected\":%s,"
      "\"power\":%s,"
      "\"fanSpeed\":\"%s\","
      "\"fan_speed\":%d"
    "}",
    DEVICE_ID.c_str(),
    snapshot.temperature,
    snapshot.humidity,
    snapshot.pm25,
    snapshot.pm10,
    snapshot.mqRaw,
    snapshot.gasAlert ? "true" : "false",
    state.devicePower ? "true" : "false",
    speedNameFromIndex(state.stepIndex),
    AppConfig::SPEED_STEPS[state.stepIndex]
  );

  Serial.print("Current stepIndex: ");
  Serial.println(state.stepIndex);
  client.publish(TELEMETRY_TOPIC.c_str(), payload);
  Serial.println(payload);
}
