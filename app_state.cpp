#include "app_state.h"
#include "app_config.h"

String DEVICE_ID = "AIR203";
String TELEMETRY_TOPIC;
String CMD_TOPIC;
String ACK_TOPIC;

WiFiClientSecure net;
PubSubClient client(net);
DHT dht(AppConfig::DHT_PIN, AppConfig::DHT_TYPE);
Adafruit_PM25AQI pms;
Preferences prefs;
BLECharacteristic* ackChar = nullptr;

AppState state = {
  0,
  0,
  HIGH,
  HIGH,
  0,
  false,
  false,
  false,
};
