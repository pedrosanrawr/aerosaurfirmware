#pragma once

void setupFanControl();
void applyFanOutput(const char* reason = nullptr);
void handleFanButton();
int currentAppliedPercent();
int speedIndexFromName(const String& name);
const char* speedNameFromIndex(int idx);
