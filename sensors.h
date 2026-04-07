#pragma once

struct SensorSnapshot {
  float temperature;
  float humidity;
  int mqRaw;
  bool gasAlert;
  bool pmsValid;
  int pm25;
  int pm10;
};

void initSensors();
void syncTime();
SensorSnapshot readSensorSnapshot();
