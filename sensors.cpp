#include <Arduino.h>
#include <time.h>

#include "app_config.h"
#include "app_state.h"
#include "sensors.h"

void initSensors() {
  Serial2.begin(9600, SERIAL_8N1, AppConfig::PMS_RX, AppConfig::PMS_TX);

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

SensorSnapshot readSensorSnapshot() {
  SensorSnapshot snapshot;
  snapshot.temperature = dht.readTemperature();
  snapshot.humidity = dht.readHumidity();
  snapshot.mqRaw = analogRead(AppConfig::MQ135_PIN);
  snapshot.gasAlert = snapshot.mqRaw > 1800;

  PM25_AQI_Data data;
  snapshot.pmsValid = pms.read(&data);
  snapshot.pm25 = snapshot.pmsValid ? data.pm25_standard : -1;
  snapshot.pm10 = snapshot.pmsValid ? data.pm10_standard : -1;

  return snapshot;
}
