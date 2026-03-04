# ESP32 Resilient OTA Firmware System

A fail-safe Over-The-Air firmware update framework for ESP32 designed to ensure reliable firmware upgrades without bricking the device.

## Key Features

- OTA firmware updates via HTTP
- Checksum-based firmware integrity verification
- Automatic rollback protection
- NVS-backed boot state persistence
- Crash detection using reset reason
- Lightweight logging using LittleFS

## System Architecture

OTA State Machine:

IDLE  
↓  
DOWNLOADING  
↓  
VERIFYING  
↓  
SWITCHING  
↓  
PENDING_VERIFY  
↓  
VALID / INVALID  
↓  
ROLLBACK / SAFE_MODE

## Hardware

ESP32 Development Board

## Technologies Used

- Embedded C
- ESP32 WiFi stack
- HTTP firmware updates
- LittleFS filesystem
- NVS persistent storage

## Firmware Control

Serial Commands:

u → Trigger OTA update  
c → Trigger system crash (testing recovery)

## Author

Glisten Joshy
