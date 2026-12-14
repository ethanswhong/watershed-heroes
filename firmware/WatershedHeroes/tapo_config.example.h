#pragma once
// Copy to tapo_config.h (gitignored); keep credentials and tokens private.
// ESP32 needs its own 2.4 GHz Wi-Fi with IP routing to Mac and TP15.
// On campus, a registered IoT device may connect but still be firewalled.
#define TAPO_WIFI_SSID "YOUR_ESP32_WIFI_NAME"
#define TAPO_WIFI_PASSWORD "YOUR_ESP32_WIFI_PASSWORD"

// 0 = pump disabled (default); 1 = legacy KLAP (NOT for TPAP TP15);
// 2 = Mac Python TPAP bridge (the verified p100() approach).
#define TAPO_CONTROL_MODE 2
#define TAPO_BRIDGE_URL "http://YOUR_MAC_REACHABLE_IP:8765"
#define TAPO_BRIDGE_TOKEN "CHOOSE_A_LONG_RANDOM_SECRET"

// Only used by mode 1, not mode 2:
#define TAPO_IP ""
#define TAPO_USER ""
#define TAPO_PASSWORD ""
