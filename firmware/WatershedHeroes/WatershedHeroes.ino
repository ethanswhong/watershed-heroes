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
#include <Preferences.h>
#include "web_index.h"   // WEB_INDEX_GZ[] and WEB_INDEX_GZ_LEN, made by tools/build.py

// ------------------------- change these to match your model -------------------------
const char *AP_NAME     = "WatershedHeroes";
const char *AP_PASSWORD = "savethelake";   // at least 8 characters, or "" for an open network
const int   LED_PIN     = 32;               // data pin of the NeoPixel strip
const int   LED_COUNT   = 12;              // how many LEDs light the fibers
const int   BRIGHTNESS  = 120;             // 0..255; keep it low if you power the LEDs from USB
// -------------------------------------------------------------------------------------

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);
DNSServer dns;
Preferences prefs;
uint8_t upstreamMask=7; // all upstream until configured
const char *PLACENAMES[]={"forest","farm","city"};
void sendZones(){
 String out="{";
 for(int i=0;i<3;i++){
  if(i)out+=",";
  out+="\"";out+=PLACENAMES[i];out+="\":";
  out+=(upstreamMask&(1U<<i))?"true":"false";
 }
 out+="}";
 server.sendHeader("Cache-Control","no-store");
 server.send(200,"application/json",out);
}
void setZone(){
 String name=server.arg("zone"),side=server.arg("side");
 int id=-1;
 for(int i=0;i<3;i++)if(name==PLACENAMES[i])id=i;
 if(id<0||(side!="upstream"&&side!="downstream")){
  server.send(400,"application/json","{\"error\":\"Invalid zone or side\"}");return;
 }
 if(side=="upstream")upstreamMask|=(1U<<id);
 else upstreamMask&=~(1U<<id);
 prefs.putUChar("zones",upstreamMask);
 sendZones();
}
// Control panel is for facilitators. Access limited only by the Wi-Fi AP password.
const char CONTROL_HTML[] PROGMEM=R"CTRL(<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Watershed Control</title>
<style>*{box-sizing:border-box}body{font:16px system-ui,-apple-system,sans-serif;background:#f4f6f8;color:#263342;padding:20px;margin:0}
main{max-width:540px;margin:auto}h1{font-size:27px;margin:0}p{color:#53616e;line-height:1.5}
.place{background:#fff;border:1px solid #dbe1e6;border-radius:14px;padding:18px;margin:12px 0}
.head{display:flex;justify-content:space-between;align-items:center}.name{font-size:20px;font-weight:750}
.opts{display:flex;gap:8px;margin-top:13px}button{flex:1;padding:13px 6px;border:2px solid #d1dae2;border-radius:11px;background:#fff;font:inherit;font-weight:650}
button.active{background:#dff3e7;border-color:#27885d;color:#176442}button.down.active{background:#e7eaee;border-color:#8993a0;color:#3b4758}
#status{min-height:22px;font-size:14px}a{color:#235ca5}</style></head><body><main>
<h1>Watershed Control</h1><p>Choose which places are before or after the reservoir. The children's screen updates automatically.</p>
<div id="places"></div><p id="status">Connecting…</p><p><a href="/" target="_blank">Open children's game</a></p>
</main><script>
const names=['forest','farm','city'],data={forest:true,farm:true,city:true};
function draw(){
 document.getElementById('places').innerHTML=names.map(function(z){
 return '<div class="place"><div class="head"><span class="name">'+z[0].toUpperCase()+z.slice(1)+'</span><span>'+(data[z]?'Before reservoir':'After reservoir')+'</span></div><div class="opts"><button class="'+(data[z]?'active':'')+'" onclick="setPlace(\''+z+'\',true)">Upstream</button><button class="down '+(!data[z]?'active':'')+'" onclick="setPlace(\''+z+'\',false)">Downstream</button></div></div>';
 }).join('');
}
async function refresh(){
 try{var r=await fetch('/api/zones',{cache:'no-store'});if(!r.ok)throw Error('offline');Object.assign(data,await r.json());draw();document.getElementById('status').textContent='Connected · settings saved on ESP32';}
 catch(e){document.getElementById('status').textContent='ESP32 unavailable. Check WatershedHeroes Wi-Fi.';}
}
async function setPlace(z,up){
 document.getElementById('status').textContent='Saving…';
 try{var r=await fetch('/api/zones',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'zone='+z+'&side='+(up?'upstream':'downstream')});if(!r.ok)throw Error('save');Object.assign(data,await r.json());draw();document.getElementById('status').textContent='Saved · children's screen will update';}
 catch(e){document.getElementById('status').textContent='Save failed. Try again.';}
}
draw();refresh();setInterval(refresh,4000);
</script></body></html>)CTRL";
void sendControl(){
 server.sendHeader("Cache-Control","no-store");
 server.send_P(200,"text/html",CONTROL_HTML);
}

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
  server.sendHeader("Cache-Control","no-cache");
  server.send_P(200,"text/html",WEB_INDEX_HTML);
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

  prefs.begin("watershed",false);
  upstreamMask=prefs.getUChar("zones",7)&7;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME, AP_PASSWORD);
  WiFi.setSleep(false);
  IPAddress ip = WiFi.softAPIP();
  dns.start(53, "*", ip);   // every web address leads to the ESP32

  server.on("/", sendSite);
  server.on("/index.html", sendSite);
  server.on("/api/lake", handleLake);
  server.on("/api/zones",HTTP_GET,sendZones);
  server.on("/api/zones",HTTP_POST,setZone);
  server.on("/control",HTTP_GET,sendControl);
  server.on("/api/ping", sendState);
  server.on("/hotspot-detect.html", appleOk);
  server.on("/library/test/success.html", appleOk);
  server.on("/generate_204", android204);
  server.on("/gen_204", android204);
  server.onNotFound(sendSite);
  server.begin();

  Serial.printf("\nWatershed Heroes ready. Join Wi-Fi \"%s\" and open http://%s\n", AP_NAME, ip.toString().c_str());
  Serial.printf("Website: %u bytes (HTML)\n", (unsigned)WEB_INDEX_HTML_LEN);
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
