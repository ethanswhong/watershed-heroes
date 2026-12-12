/*
  Watershed Heroes — ESP32 firmware
  ---------------------------------
  * Makes its own Wi-Fi network: "WatershedHeroes" (password below).
  * Serves the touchscreen website (web_index.h, made by tools/build.py) at http://192.168.4.1
    — any address typed in the tablet's browser also opens the site.
  * The website tells the ESP32 how the lake looks:
        GET /api/lake?state=clear | green | verygreen | hab | party
        GET /api/ping      -> {"ok":true,"lake":"clear"}
    and the ESP32 drives the fiber-optic "algae" lights to match.

  Lights: a WS2812 / NeoPixel strip (or ring) under the bowl, data wire on LED_PIN.
  Needs the "Adafruit NeoPixel" library and the "esp32" board package (Espressif) 3.x.
  Board: any ESP32 dev board (Tools > Board > ESP32 Dev Module).
*/

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Adafruit_NeoPixel.h>
#include "web_index.h"   // WEB_INDEX_GZ[] and WEB_INDEX_GZ_LEN, made by tools/build.py

// ------------------------- change these to match your model -------------------------
const char *AP_NAME     = "WatershedHeroes";
const char *AP_PASSWORD = "savethelake";   // at least 8 characters, or "" for an open network
const int   LED_PIN     = 5;               // data pin of the NeoPixel strip
const int   LED_COUNT   = 12;              // how many LEDs light the fibers
const int   BRIGHTNESS  = 120;             // 0..255; keep it low if you power the LEDs from USB
// -------------------------------------------------------------------------------------

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);
DNSServer dns;

enum Lake { CLEAR, GREEN, VERYGREEN, HAB, PARTY };
Lake lake = CLEAR;
const char *LAKE_NAMES[] = { "clear", "green", "verygreen", "hab", "party" };

// Colors fade smoothly from the old state to the new one.
float cur[3] = { 0, 0, 0 };
unsigned long lastFrame = 0;

struct RGB { uint8_t r, g, b; };
// Base colors for each lake state (same story as the website's lake meter)
const RGB BASE[] = {
  { 40, 120, 255 },   // clear: calm blue
  { 90, 220, 60 },    // green: a little algae, still okay
  { 20, 170, 10 },    // very green
  { 0, 190, 150 },    // HAB: teal cyanobacteria (flashes with warning yellow)
  { 40, 120, 255 }    // party (sparkles on top)
};

void setLake(Lake l) {
  lake = l;
  Serial.printf("lake -> %s\n", LAKE_NAMES[l]);
}

// ------------------------------------ web ------------------------------------
void sendSite() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.setContentLength(WEB_INDEX_GZ_LEN);
  server.send(200, "text/html", "");
  server.sendContent((const char *)WEB_INDEX_GZ, WEB_INDEX_GZ_LEN);
}

void sendState() {
  String body = String("{\"ok\":true,\"lake\":\"") + LAKE_NAMES[lake] + "\"}";
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", body);
}

void handleLake() {
  String s = server.arg("state");
  for (int i = 0; i <= PARTY; i++) {
    if (s == LAKE_NAMES[i]) { setLake((Lake)i); sendState(); return; }
  }
  server.send(400, "application/json", "{\"ok\":false,\"error\":\"state must be clear, green, verygreen, hab or party\"}");
}

// Tablets check for internet when they join a network. Answering "all good" stops the
// captive-portal popup, so the site opens in the normal full-screen browser instead.
void appleOk()   { server.send(200, "text/html", "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>"); }
void android204() { server.send(204, "text/plain", ""); }

// ------------------------------------ lights ------------------------------------
void showLights(unsigned long now) {
  const RGB &b = BASE[lake];
  // ease toward the target color (about 1.5 s for a full change)
  float k = 0.04f;
  cur[0] += (b.r - cur[0]) * k;
  cur[1] += (b.g - cur[1]) * k;
  cur[2] += (b.b - cur[2]) * k;

  for (int i = 0; i < LED_COUNT; i++) {
    float r = cur[0], g = cur[1], bl = cur[2];
    float t = now / 1000.0f;
    switch (lake) {
      case CLEAR: {          // slow gentle ripple
        float w = 0.80f + 0.20f * sinf(t * 1.2f + i * 0.7f);
        r *= w; g *= w; bl *= w;
        break;
      }
      case GREEN: {          // a little shimmer
        float w = 0.75f + 0.25f * sinf(t * 1.8f + i * 1.1f);
        r *= w; g *= w; bl *= w;
        break;
      }
      case VERYGREEN: {      // thick and murky, slow
        float w = 0.55f + 0.45f * sinf(t * 0.9f + i * 0.5f);
        r *= w; g *= w; bl *= w;
        break;
      }
      case HAB: {            // warning: teal with yellow flashes, every other LED in turn
        bool flash = ((now / 350) + i) % 2 == 0;
        if (flash) { r = 255; g = 190; bl = 0; }
        break;
      }
      case PARTY: {          // rainbow sparkle for the Water Promise
        uint16_t hue = (uint16_t)(now * 20 + i * 65536L / LED_COUNT);
        uint32_t c = strip.gamma32(strip.ColorHSV(hue));
        r = (c >> 16) & 0xFF; g = (c >> 8) & 0xFF; bl = c & 0xFF;
        if (random(40) == 0) { r = g = bl = 255; }
        break;
      }
    }
    strip.setPixelColor(i, strip.Color((uint8_t)constrain(r, 0, 255), (uint8_t)constrain(g, 0, 255), (uint8_t)constrain(bl, 0, 255)));
  }
  strip.show();
}

// ------------------------------------ main ------------------------------------
void setup() {
  Serial.begin(115200);
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME, AP_PASSWORD);
  WiFi.setSleep(false);
  IPAddress ip = WiFi.softAPIP();
  dns.start(53, "*", ip);   // every web address leads to the ESP32

  server.on("/", sendSite);
  server.on("/index.html", sendSite);
  server.on("/api/lake", handleLake);
  server.on("/api/ping", sendState);
  server.on("/hotspot-detect.html", appleOk);
  server.on("/library/test/success.html", appleOk);
  server.on("/generate_204", android204);
  server.on("/gen_204", android204);
  server.onNotFound(sendSite);
  server.begin();

  Serial.printf("\nWatershed Heroes ready. Join Wi-Fi \"%s\" and open http://%s\n", AP_NAME, ip.toString().c_str());
  Serial.printf("Website: %u bytes (gzip)\n", (unsigned)WEB_INDEX_GZ_LEN);
  setLake(CLEAR);
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
  unsigned long now = millis();
  if (now - lastFrame >= 20) {   // 50 frames per second
    lastFrame = now;
    showLights(now);
  }
}
