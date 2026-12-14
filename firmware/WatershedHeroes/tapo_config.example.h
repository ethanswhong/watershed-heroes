#pragma once
// Copy to tapo_config.h (gitignored); keep credentials and tokens private.
// ESP32 needs its own 2.4 GHz Wi-Fi with IP routing to Mac and TP15.
// On campus, a registered IoT device may connect but still be firewalled.
#define TAPO_WIFI_SSID "YOUR_ESP32_WIFI_NAME"
#define TAPO_WIFI_PASSWORD "YOUR_ESP32_WIFI_PASSWORD"

// 0 = pump disabled (default); 1 = legacy KLAP (NOT for TPAP TP15);
// 2 = Mac Python TPAP bridge (known to control plug from Python);
// 3 = experimental native TPAP ESP32 (attempts actual ON/OFF; unverified TP15).
#define TAPO_CONTROL_MODE 3
#define TAPO_BRIDGE_URL ""  // unused in mode 3
#define TAPO_BRIDGE_TOKEN ""  // unused in mode 3

// TP15 local IP and account credentials for experimental direct TPAP mode 3.
// Do NOT commit the real tapo_config.h file.
#define TAPO_IP "TP15_LOCAL_IP"
#define TAPO_USER "TAPO_ACCOUNT_EMAIL"
#define TAPO_PASSWORD "TAPO_ACCOUNT_PASSWORD"
