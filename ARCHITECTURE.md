# Aerosaur Firmware Architecture

## Overview
The firmware is organized so `aerosaur.ino` only coordinates startup and the main loop.
Each module owns one responsibility.

## Files
- `aerosaur.ino`: high-level setup and loop orchestration
- `app_config.h`: pins, UUIDs, timing, and speed-step constants
- `app_state.h/.cpp`: shared runtime state and globally shared device clients
- `fan_control.h/.cpp`: PWM output, OFF-first safety logic, button handling, and fan speed naming
- `provisioning.h/.cpp`: Wi-Fi credential storage, setup-mode detection, BLE provisioning, and Wi-Fi connection
- `cloud.h/.cpp`: AWS IoT connection, MQTT command handling, and ACK publishing
- `sensors.h/.cpp`: sensor initialization, time sync, and sensor reads
- `telemetry.h/.cpp`: topic setup and telemetry publish scheduling
- `secrets.h`: AWS certificates and endpoint secrets

## Runtime Flow
1. `setup()` initializes topics and checks whether the device should enter provisioning mode.
2. If credentials are missing or setup mode is requested, BLE provisioning starts.
3. Otherwise the firmware initializes sensors and fan control, applies the startup fan state, connects to Wi-Fi, syncs time, and connects to AWS IoT.
4. `loop()` keeps cloud connectivity alive, handles the fan button, and publishes telemetry on schedule.

## Safety Rule
Fan output is applied through `applyFanOutput()` in `fan_control.cpp`.
That keeps OFF behavior centralized:
- if power is off, applied output is `0`
- if the selected step is `OFF`, applied output is `0`
- otherwise the configured speed step is applied

## Speed Mapping
- `0` = `OFF`
- `40` = `SLOW`
- `41` = `MODERATE`
- `60` = `FAST`
