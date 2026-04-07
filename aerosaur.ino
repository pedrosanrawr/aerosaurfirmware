#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Adafruit_PM25AQI.h>

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <time.h>

#include <Preferences.h>
#include <ArduinoJson.h>

#include "secrets.h"

#define DHT_PIN 4
#define DHT_TYPE DHT22
#define MQ135_PIN 34
#define PMS_RX 16
#define PMS_TX 17

#define FAN_PWM_PIN 27
#define FAN_PWM_FREQ 25000
#define FAN_PWM_RES 10

#define BTN_PIN 14
#define DEBOUNCE_MS 180

String DEVICE_ID = "AIR203";

WiFiClientSecure net;
PubSubClient client(net);

DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_PM25AQI pms = Adafruit_PM25AQI();

Preferences prefs;

unsigned long lastMillis = 0;

const int SPEED_STEPS[] = {0, 40, 41, 60};
const int NUM_STEPS = sizeof(SPEED_STEPS) / sizeof(SPEED_STEPS[0]);
int stepIndex = 0;

int lastStableBtn = HIGH;
int lastReadBtn = HIGH;
unsigned long lastChangeMs = 0;

static BLEUUID SERVICE_UUID("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
static BLEUUID WIFI_CHAR_UUID("6e400002-b5a3-f393-e0a9-e50e24dcca9e");
static BLEUUID ACK_CHAR_UUID("6e400003-b5a3-f393-e0a9-e50e24dcca9e");

BLECharacteristic* ackChar = nullptr;

bool credsReceived = false;
bool setupMode = false;

String TELEMETRY_TOPIC;
String CMD_TOPIC;
String ACK_TOPIC;

bool devicePower = false;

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
  pinMode(BTN_PIN, INPUT_PULLUP);
  unsigned long start = millis();

  while (millis() - start < 3000) {
    if (digitalRead(BTN_PIN) == HIGH) return false;
    delay(10);
  }
  return true;
}

void setupPwm() {
  ledcAttach(FAN_PWM_PIN, FAN_PWM_FREQ, FAN_PWM_RES);
}

void setFanSpeedPercent(int percent) {
  percent = constrain(percent, 0, 100);
  int maxDuty = (1 << FAN_PWM_RES) - 1;
  int duty = map(percent, 0, 100, maxDuty, 0);
  ledcWrite(FAN_PWM_PIN, duty);
}

void handleFanButton() {
  int reading = digitalRead(BTN_PIN);

  if (reading != lastReadBtn) {
    lastChangeMs = millis();
    lastReadBtn = reading;
  }

  if ((millis() - lastChangeMs) > DEBOUNCE_MS && reading != lastStableBtn) {
    lastStableBtn = reading;

    if (lastStableBtn == LOW) {
      devicePower = true;
      stepIndex = (stepIndex + 1) % NUM_STEPS;
      setFanSpeedPercent(SPEED_STEPS[stepIndex]);

      Serial.print("Button pressed -> Speed step ");
      Serial.print(stepIndex);
      Serial.print(" (");
      Serial.print(SPEED_STEPS[stepIndex]);
      Serial.println("%)");
    }
  }
}

class WifiWriteCallbacks : public BLECharacteristicCallbacks {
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

    if (deviceId && String(deviceId).length() > 0) {
      if (String(deviceId) != DEVICE_ID) {
        if (ackChar) {
          ackChar->setValue("{\"ok\":false,\"err\":\"device_mismatch\"}");
          ackChar->notify();
        }
        return;
      }
    }

    saveWifiCreds(String(ssid), String(pass ? pass : ""));
    credsReceived = true;

    if (ackChar) {
      ackChar->setValue("{\"ok\":true}");
      ackChar->notify();
    }
  }
};

void startBleProvisioning(const String& deviceId) {
  String bleName = "AEROSAUR-" + deviceId;

  BLEDevice::init(bleName.c_str());
  BLEServer* server = BLEDevice::createServer();
  BLEService* service = server->createService(SERVICE_UUID);

  BLECharacteristic* wifiChar = service->createCharacteristic(
    WIFI_CHAR_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );
  wifiChar->setCallbacks(new WifiWriteCallbacks());

  ackChar = service->createCharacteristic(
    ACK_CHAR_UUID,
    BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ
  );
  ackChar->addDescriptor(new BLE2902());

  service->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->start();

  Serial.print("BLE provisioning. Name: ");
  Serial.println(bleName);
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

  // IMPORTANT: increase MQTT buffer size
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


void initSensors() {
  Serial2.begin(9600, SERIAL_8N1, PMS_RX, PMS_TX);

  dht.begin();

  if (!pms.begin_UART(&Serial2)) {
    Serial.println("Could not find PMS5003!");
  } else {
    Serial.println("PMS5003 found!");
  }
}

void syncTime() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  Serial.print("Syncing time");
  time_t now = time(nullptr);
  int tries = 0;

  while (now < 1700000000 && tries < 30) {
    delay(500);
    Serial.print(".");
    now = time(nullptr);
    tries++;
  }
  Serial.println();
  Serial.print("Epoch: ");
  Serial.println((long)now);
}

int speedIndexFromName(const String& s) {
  String u = s;
  u.toUpperCase();
  if (u == "SLOW") return 1;
  if (u == "MODERATE") return 2;
  if (u == "FAST") return 3;
  return -1;
}

const char* speedNameFromIndex(int idx) {
  if (idx == 1) return "SLOW";
  if (idx == 2) return "MODERATE";
  if (idx == 3) return "FAST";
  return "OFF";
}

void publishAck(const char* cmdId, const char* status, bool clearedWifiCredentials = false) {
  StaticJsonDocument<256> ack;
  ack["deviceId"] = DEVICE_ID;
  if (cmdId) ack["cmdId"] = cmdId;
  ack["status"] = status;
  ack["power"] = devicePower;
  ack["fanSpeed"] = speedNameFromIndex(stepIndex);
  ack["fan_speed"] = SPEED_STEPS[stepIndex];
  if (clearedWifiCredentials) ack["clearWifiCredentials"] = true;
  ack["ts"] = (long)time(nullptr);

  char out[256];
  serializeJson(ack, out);

  client.publish(ACK_TOPIC.c_str(), out);
  Serial.print("ACK -> ");
  Serial.println(out);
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
      publishAck(cmdId, "ACKED", true);
      clearWifiCreds();
      delay(400);
      client.disconnect();
      WiFi.disconnect(true, true);
      ESP.restart();
      return;
    }
  }

  if (doc["clearWifiCredentials"] == true) {
    Serial.println("clearWifiCredentials command received");
    publishAck(cmdId, "ACKED", true);
    clearWifiCreds();
    delay(400);
    client.disconnect();
    WiFi.disconnect(true, true);
    ESP.restart();
    return;
  }

  bool changed = false;

  if (doc.containsKey("power")) {
    bool requestedPower = doc["power"].as<bool>();
    Serial.print("power field received: ");
    Serial.println(requestedPower ? "true" : "false");

    devicePower = requestedPower;
    changed = true;

    if (!devicePower) {
      stepIndex = 0;
      setFanSpeedPercent(0);
      Serial.println("Power OFF applied");
    } else {
      if (stepIndex == 0) stepIndex = 1;
      setFanSpeedPercent(SPEED_STEPS[stepIndex]);
      Serial.print("Power ON applied, stepIndex now: ");
      Serial.println(stepIndex);
      Serial.print("Applied fan percent: ");
      Serial.println(SPEED_STEPS[stepIndex]);
    }
  } else {
    Serial.println("No power field in payload");
  }

  if (doc.containsKey("fanSpeed")) {
    String s = doc["fanSpeed"].as<String>();
    Serial.print("fanSpeed field received: ");
    Serial.println(s);

    int idx = speedIndexFromName(s);
    Serial.print("Mapped fanSpeed index: ");
    Serial.println(idx);

    if (idx >= 0) {
      stepIndex = idx;
      changed = true;

      if (devicePower) {
        setFanSpeedPercent(SPEED_STEPS[stepIndex]);
        Serial.println("fanSpeed applied while power is ON");
      } else {
        setFanSpeedPercent(0);
        Serial.println("fanSpeed stored while power is OFF");
      }

      Serial.print("fanSpeed applied, new stepIndex: ");
      Serial.println(stepIndex);
      Serial.print("Applied fan percent: ");
      Serial.println(devicePower ? SPEED_STEPS[stepIndex] : 0);
    } else {
      Serial.println("fanSpeed value not recognized");
    }
  } else {
    Serial.println("No fanSpeed field in payload");
  }

  Serial.print("Final devicePower: ");
  Serial.println(devicePower ? "true" : "false");
  Serial.print("Final stepIndex: ");
  Serial.println(stepIndex);
  Serial.print("Final fan percent: ");
  Serial.println(SPEED_STEPS[stepIndex]);

  publishAck(cmdId, changed ? "ACKED" : "IGNORED");

  Serial.print("ACK status sent: ");
  Serial.println(changed ? "ACKED" : "IGNORED");
  Serial.println("================================");
}

void setup() {
  Serial.begin(115200);
  Serial.println("Aerosaur Started");

  //clearWifiCreds();

  TELEMETRY_TOPIC = "devices/" + DEVICE_ID + "/readings";
  CMD_TOPIC       = "devices/" + DEVICE_ID + "/cmd";
  ACK_TOPIC       = "devices/" + DEVICE_ID + "/ack";

  setupMode = checkSetupMode();

  String ssid, pass;
  bool hasCreds = loadWifiCreds(ssid, pass);

  if (setupMode || !hasCreds) {
    Serial.println("Entering BLE provisioning mode");
    setupMode = true;    
    startBleProvisioning(DEVICE_ID);
    return;
  }

  initSensors();

  setupPwm();
  pinMode(BTN_PIN, INPUT_PULLUP);
  setFanSpeedPercent(SPEED_STEPS[stepIndex]);

  if (!connectToWiFiStored(ssid, pass)) {
    Serial.println("WiFi failed, switching to BLE provisioning");
    startBleProvisioning(DEVICE_ID);
    setupMode = true;
    return;
  }

  syncTime();
  connectToAWS();
}


void loop() {
  if (setupMode) {
    if (credsReceived) {
      delay(800);
      ESP.restart();
    }
    delay(50);
    return;
  }

  if (!client.connected()) {
    connectToAWS();
  }
  client.loop(); 

  handleFanButton();

  if (millis() - lastMillis > 3000) {
    lastMillis = millis();

    float temperature = dht.readTemperature();
    float humidity = dht.readHumidity();

    int mqRaw = analogRead(MQ135_PIN);
    bool gasAlert = mqRaw > 1800;

    PM25_AQI_Data data;
    bool pmsValid = pms.read(&data);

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
      temperature,
      humidity,
      pmsValid ? data.pm25_standard : -1,
      pmsValid ? data.pm10_standard : -1,
      mqRaw,
      gasAlert ? "true" : "false",
      devicePower ? "true" : "false",
      speedNameFromIndex(stepIndex),
      SPEED_STEPS[stepIndex]
    );

    Serial.print("Current stepIndex: ");
    Serial.println(stepIndex);
    client.publish(TELEMETRY_TOPIC.c_str(), payload);
    Serial.println(payload);
  }
}
