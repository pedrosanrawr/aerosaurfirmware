#pragma once

#include <Arduino.h>

namespace AppConfig {
static const uint8_t DHT_PIN = 4;
static const uint8_t DHT_TYPE = 22;
static const uint8_t MQ135_PIN = 34;
static const uint8_t PMS_RX = 16;
static const uint8_t PMS_TX = 17;

static const uint8_t FAN_PWM_PIN = 27;
static const uint32_t FAN_PWM_FREQ = 25000;
static const uint8_t FAN_PWM_RES = 10;

static const uint8_t BTN_PIN = 14;
static const unsigned long DEBOUNCE_MS = 180;

static const int SPEED_STEPS[] = {0, 40, 41, 60};
static const size_t NUM_STEPS = sizeof(SPEED_STEPS) / sizeof(SPEED_STEPS[0]);

static const char* SERVICE_UUID = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static const char* WIFI_CHAR_UUID = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
static const char* ACK_CHAR_UUID = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";

static const unsigned long TELEMETRY_INTERVAL_MS = 3000;
}
