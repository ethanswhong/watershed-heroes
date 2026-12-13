#pragma once
// COPY this file to tapo_config.h in the same sketch folder.
// DO NOT commit tapo_config.h: it contains private account credentials.
// Use a dedicated home/phone-hotspot Wi-Fi with device-to-device access.
// ESP32 and TP15 must join this same 2.4GHz network.
#define TAPO_WIFI_SSID "YOUR_2_4GHZ_WIFI_NAME"
#define TAPO_WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
// Reserve this IP in your router after Tapo App setup.
#define TAPO_IP "192.168.1.50"
// Credentials for the account used in the Tapo App; NEVER share publicly.
#define TAPO_USER "YOUR_TAPO_ACCOUNT_EMAIL"
#define TAPO_PASSWORD "YOUR_TAPO_ACCOUNT_PASSWORD"
