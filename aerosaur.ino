#include <Arduino.h>

#include "app_state.h"
#include "fan_control.h"
#include "provisioning.h"
#include "sensors.h"
#include "telemetry.h"
#include "cloud.h"

void setup() {
  Serial.begin(115200);
  Serial.println("Aerosaur Started");

  setupTopics();

  state.setupMode = checkSetupMode();

  String ssid, pass;
  bool hasCreds = loadWifiCreds(ssid, pass);

  if (state.setupMode || !hasCreds) {
    enterBleProvisioningMode();
    return;
  }

  initSensors();
  setupFanControl();
  applyFanOutput("Startup state");

  if (!connectToWiFiStored(ssid, pass)) {
    Serial.println("WiFi failed, switching to BLE provisioning");
    enterBleProvisioningMode();
    return;
  }

  syncTime();
  connectToAWS();
}

void loop() {
  if (state.setupMode) {
    handleProvisioningLoop();
    return;
  }

  ensureCloudConnected();
  handleFanButton();
  publishTelemetryIfDue();
}
