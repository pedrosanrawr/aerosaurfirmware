#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <time.h>

#include "secrets.h"
#include "app_config.h"
#include "app_state.h"
#include "fan_control.h"
#include "provisioning.h"
#include "cloud.h"

namespace {
void publishAck(const char* cmdId, const char* status, bool clearedWifiCredentials = false) {
  StaticJsonDocument<256> ack;
  ack["deviceId"] = DEVICE_ID;
  if (cmdId) ack["cmdId"] = cmdId;
  ack["status"] = status;
  ack["power"] = state.devicePower;
  ack["fanSpeed"] = speedNameFromIndex(state.stepIndex);
  ack["fan_speed"] = AppConfig::SPEED_STEPS[state.stepIndex];
  if (clearedWifiCredentials) ack["clearWifiCredentials"] = true;
  ack["ts"] = (long)time(nullptr);

  char out[256];
  serializeJson(ack, out);

  client.publish(ACK_TOPIC.c_str(), out);
  Serial.print("ACK -> ");
  Serial.println(out);
}

void restartIntoProvisioning(const char* cmdId) {
  publishAck(cmdId, "ACKED", true);
  clearWifiCreds();
  delay(400);
  client.disconnect();
  WiFi.disconnect(true, true);
  ESP.restart();
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String msg;
  msg.reserve(length + 1);
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }

  Serial.println("================================");
  Serial.print("MQTT msg on topic: ");
  Serial.println(topic);
  Serial.print("Raw payload: ");
  Serial.println(msg);

  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, msg);
  if (err) {
    Serial.print("JSON parse failed: ");
    Serial.println(err.c_str());
    Serial.println("================================");
    return;
  }

  Serial.println("JSON parsed successfully");

  const char* cmdId = doc["cmdId"];
  if (cmdId) {
    Serial.print("cmdId: ");
    Serial.println(cmdId);
  } else {
    Serial.println("cmdId: <none>");
  }

  if (doc.containsKey("cmd")) {
    const char* cmd = doc["cmd"];
    Serial.print("cmd field: ");
    Serial.println(cmd ? cmd : "<null>");

    if (cmd && String(cmd) == "factory_reset") {
      Serial.println("Factory reset command received");
      restartIntoProvisioning(cmdId);
      return;
    }
  }

  if (doc["clearWifiCredentials"] == true) {
    Serial.println("clearWifiCredentials command received");
    restartIntoProvisioning(cmdId);
    return;
  }

  bool changed = false;

  if (doc.containsKey("power")) {
    bool requestedPower = doc["power"].as<bool>();
    Serial.print("power field received: ");
    Serial.println(requestedPower ? "true" : "false");

    state.devicePower = requestedPower;
    changed = true;

    if (!state.devicePower) {
      state.stepIndex = 0;
      applyFanOutput("Power OFF applied");
    } else {
      if (state.stepIndex == 0) state.stepIndex = 1;
      applyFanOutput("Power ON applied");
      Serial.print("Power ON applied, stepIndex now: ");
      Serial.println(state.stepIndex);
    }
  } else {
    Serial.println("No power field in payload");
  }

  if (doc.containsKey("fanSpeed")) {
    String speed = doc["fanSpeed"].as<String>();
    Serial.print("fanSpeed field received: ");
    Serial.println(speed);

    int idx = speedIndexFromName(speed);
    Serial.print("Mapped fanSpeed index: ");
    Serial.println(idx);

    if (idx >= 0) {
      state.stepIndex = idx;
      changed = true;

      state.devicePower = state.stepIndex != 0;
      applyFanOutput(state.devicePower ? "fanSpeed applied while power is ON" : "fanSpeed stored while power is OFF");

      Serial.print("fanSpeed applied, new stepIndex: ");
      Serial.println(state.stepIndex);
      Serial.print("Applied fan percent: ");
      Serial.println(currentAppliedPercent());
    } else {
      Serial.println("fanSpeed value not recognized");
    }
  } else {
    Serial.println("No fanSpeed field in payload");
  }

  Serial.print("Final devicePower: ");
  Serial.println(state.devicePower ? "true" : "false");
  Serial.print("Final stepIndex: ");
  Serial.println(state.stepIndex);
  Serial.print("Final fan percent: ");
  Serial.println(currentAppliedPercent());

  publishAck(cmdId, changed ? "ACKED" : "IGNORED");

  Serial.print("ACK status sent: ");
  Serial.println(changed ? "ACKED" : "IGNORED");
  Serial.println("================================");
}
}

void connectToAWS() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Skipping AWS connect: WiFi not connected");
    return;
  }

  net.setCACert(AWS_CERT_CA);
  net.setCertificate(AWS_CERT_CRT);
  net.setPrivateKey(AWS_CERT_PRIVATE);

  client.setServer(AWS_IOT_ENDPOINT, 8883);
  client.setCallback(onMqttMessage);
  client.setBufferSize(1024);
  client.setKeepAlive(30);

  while (!client.connected()) {
    Serial.print("Connecting AWS IoT...");
    if (client.connect(DEVICE_ID.c_str())) {
      Serial.println(" OK");

      bool subOk = client.subscribe(CMD_TOPIC.c_str());
      Serial.print("Subscribed to ");
      Serial.print(CMD_TOPIC);
      Serial.print(" -> ");
      Serial.println(subOk ? "SUCCESS" : "FAILED");
    } else {
      Serial.print(" failed rc=");
      Serial.print(client.state());
      Serial.println(" retry...");
      delay(1000);
    }
  }
}

void ensureCloudConnected() {
  if (!client.connected()) {
    connectToAWS();
  }
  client.loop();
}
