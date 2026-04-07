#include <Arduino.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <ArduinoJson.h>

#include "app_config.h"
#include "app_state.h"
#include "provisioning.h"

void saveWifiCreds(const String& ssid, const String& pass) {
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

bool loadWifiCreds(String& ssid, String& pass) {
  prefs.begin("wifi", true);
  ssid = prefs.getString("ssid", "");
  pass = prefs.getString("pass", "");
  prefs.end();
  return ssid.length() > 0;
}

void clearWifiCreds() {
  prefs.begin("wifi", false);
  prefs.remove("ssid");
  prefs.remove("pass");
  prefs.end();
  Serial.println("Factory reset: WiFi creds cleared.");
}

bool checkSetupMode() {
  pinMode(AppConfig::BTN_PIN, INPUT_PULLUP);
  unsigned long start = millis();

  while (millis() - start < 3000) {
    if (digitalRead(AppConfig::BTN_PIN) == HIGH) return false;
    delay(10);
  }
  return true;
}

namespace {
class WifiWriteCallbacks : public BLECharacteristicCallbacks {
 public:
  void onWrite(BLECharacteristic* pChar) override {
    String value = String(pChar->getValue().c_str());
    if (value.length() == 0) return;

    StaticJsonDocument<256> doc;
    DeserializationError err = deserializeJson(doc, value);
    if (err) {
      if (ackChar) {
        ackChar->setValue("{\"ok\":false,\"err\":\"bad_json\"}");
        ackChar->notify();
      }
      return;
    }

    const char* ssid = doc["ssid"];
    const char* pass = doc["pass"];
    const char* deviceId = doc["deviceId"];

    if (!ssid || strlen(ssid) == 0) {
      if (ackChar) {
        ackChar->setValue("{\"ok\":false,\"err\":\"ssid_required\"}");
        ackChar->notify();
      }
      return;
    }

    if (deviceId && String(deviceId).length() > 0 && String(deviceId) != DEVICE_ID) {
      if (ackChar) {
        ackChar->setValue("{\"ok\":false,\"err\":\"device_mismatch\"}");
        ackChar->notify();
      }
      return;
    }

    saveWifiCreds(String(ssid), String(pass ? pass : ""));
    state.credsReceived = true;

    if (ackChar) {
      ackChar->setValue("{\"ok\":true}");
      ackChar->notify();
    }
  }
};
}

void startBleProvisioning(const String& deviceId) {
  String bleName = "AEROSAUR-" + deviceId;

  BLEDevice::init(bleName.c_str());
  BLEServer* server = BLEDevice::createServer();
  BLEService* service = server->createService(AppConfig::SERVICE_UUID);

  BLECharacteristic* wifiChar = service->createCharacteristic(
    AppConfig::WIFI_CHAR_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );
  wifiChar->setCallbacks(new WifiWriteCallbacks());

  ackChar = service->createCharacteristic(
    AppConfig::ACK_CHAR_UUID,
    BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ
  );
  ackChar->addDescriptor(new BLE2902());

  service->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(AppConfig::SERVICE_UUID);
  adv->start();

  Serial.print("BLE provisioning. Name: ");
  Serial.println(bleName);
}

void enterBleProvisioningMode() {
  Serial.println("Entering BLE provisioning mode");
  state.setupMode = true;
  startBleProvisioning(DEVICE_ID);
}

void handleProvisioningLoop() {
  if (state.credsReceived) {
    delay(800);
    ESP.restart();
  }
  delay(50);
}

bool connectToWiFiStored(const String& ssid, const String& pass) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());

  Serial.print("Connecting to WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(400);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected");
    Serial.println(WiFi.localIP());
    return true;
  }

  Serial.println("WiFi failed");
  return false;
}
