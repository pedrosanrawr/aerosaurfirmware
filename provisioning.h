#pragma once

bool checkSetupMode();
bool loadWifiCreds(String& ssid, String& pass);
void saveWifiCreds(const String& ssid, const String& pass);
void clearWifiCreds();
void startBleProvisioning(const String& deviceId);
void enterBleProvisioningMode();
void handleProvisioningLoop();
bool connectToWiFiStored(const String& ssid, const String& pass);
