#include <Arduino.h>

#include "app_config.h"
#include "app_state.h"
#include "fan_control.h"

namespace {
void setFanSpeedPercent(int percent) {
  percent = constrain(percent, 0, 100);
  int maxDuty = (1 << AppConfig::FAN_PWM_RES) - 1;
  int duty = map(percent, 0, 100, 0, maxDuty);
  ledcWrite(AppConfig::FAN_PWM_PIN, duty);
}
}

void setupFanControl() {
  ledcAttach(AppConfig::FAN_PWM_PIN, AppConfig::FAN_PWM_FREQ, AppConfig::FAN_PWM_RES);
  pinMode(AppConfig::BTN_PIN, INPUT_PULLUP);
}

int currentAppliedPercent() {
  if (!state.devicePower || state.stepIndex <= 0) return 0;
  return AppConfig::SPEED_STEPS[state.stepIndex];
}

void applyFanOutput(const char* reason) {
  int appliedPercent = currentAppliedPercent();
  setFanSpeedPercent(appliedPercent);

  if (reason) {
    Serial.print(reason);
    Serial.print(" -> applied fan percent: ");
    Serial.println(appliedPercent);
  }
}

void handleFanButton() {
  int reading = digitalRead(AppConfig::BTN_PIN);

  if (reading != state.lastReadBtn) {
    state.lastChangeMs = millis();
    state.lastReadBtn = reading;
  }

  if ((millis() - state.lastChangeMs) > AppConfig::DEBOUNCE_MS && reading != state.lastStableBtn) {
    state.lastStableBtn = reading;

    if (state.lastStableBtn == LOW) {
      state.stepIndex = (state.stepIndex + 1) % AppConfig::NUM_STEPS;
      state.devicePower = state.stepIndex != 0;
      applyFanOutput("Button change");

      Serial.print("Button pressed -> Speed step ");
      Serial.print(state.stepIndex);
      Serial.print(" (");
      Serial.print(AppConfig::SPEED_STEPS[state.stepIndex]);
      Serial.println("%)");
    }
  }
}

int speedIndexFromName(const String& name) {
  String normalized = name;
  normalized.toUpperCase();
  if (normalized == "SLOW") return 1;
  if (normalized == "MODERATE") return 2;
  if (normalized == "FAST") return 3;
  if (normalized == "OFF") return 0;
  return -1;
}

const char* speedNameFromIndex(int idx) {
  if (idx == 1) return "SLOW";
  if (idx == 2) return "MODERATE";
  if (idx == 3) return "FAST";
  return "OFF";
}
