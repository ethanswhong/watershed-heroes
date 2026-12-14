# Watershed Heroes — touchscreen site on an ESP32

**Try it online:** https://xintongli-0201.github.io/watershed-heroes/ (the lake lights only react when the site is opened from the ESP32)

Kids pick behaviors on a tablet. The ESP32 serves the website **and** changes the fiber-optic "algae" lights in the lake bowl to match.

```
docs/index.html                         the whole website (one file, all pictures are inline SVG, no internet needed)
firmware/WatershedHeroes/              Arduino sketch for the ESP32
  WatershedHeroes.ino                    Wi-Fi network + web server + lights
  web_index.h                            the website, embedded in flash (made by tools/build.py — don't edit)
tools/build.py                         embeds docs/index.html into web_index.h
tools/serve.py                         test the site on a laptop without the ESP32
```

## Try it on a laptop

```bash
python3 tools/serve.py
```

Open http://localhost:8000. The terminal prints `LIGHTS -> green` and so on every time the real lights would change.

## Put it on the ESP32

1. Arduino IDE → Boards Manager: install **esp32 by Espressif** (3.x). Library Manager: install **Adafruit NeoPixel**.
2. After every change to `docs/index.html`, run:
   ```bash
   python3 tools/build.py
   ```
3. Open `firmware/WatershedHeroes/WatershedHeroes.ino`, choose **ESP32 Dev Module**, and upload.
4. On the tablet, join the Wi-Fi network **WatershedHeroes** (password `savethelake`), then open **http://192.168.4.1** in Safari or Chrome.
   Tip: on an iPad, use Share → **Add to Home Screen**. It then opens full screen, like an app.

At the top of the sketch you can change the network name and password, `LED_PIN` (default GPIO 5), `LED_COUNT` and `BRIGHTNESS`.

Size: the website is about 55 KB of raw HTML stored in flash; verify compiled firmware size for your board.

## What the lights do

| Website moment | `/api/lake?state=` | Lights |
|---|---|---|
| Home, question, good answer | `clear` | calm blue ripple |
| Wrong answer, step 1 (1.3 s) | `green` | light green shimmer |
| Wrong answer, step 2 (2.6 s) | `verygreen` | deep murky green |
| Wrong answer, step 3 (3.9 s) | `hab` | teal + flashing warning yellow |
| "I promise!" | `party` | rainbow sparkle |

The color fades smoothly between states. If you use different lights (a single RGB LED, a servo valve, a pump relay…), only change `showLights()` in the sketch; the website doesn't need to change.

## Screens

Home (pick a place) → 2 questions per place (Forest, Farm, City) → a result for each answer → once all 3 places are done, the Water Promise card → celebration.

- A wrong answer plays the lake turning green step by step and ends on the HAB warning. "Fix it! Try again" goes back to the question.
- A place counts as done when both of its questions were answered correctly.
- No voice-over: the site makes no sound.
- If nobody touches the screen for 2 minutes, it resets for the next kid.
- The page scales to any screen size, keeping the 1180×820 tablet layout.

## Facilitator control (upstream vs downstream)
Connect to the ESP32's `WatershedHeroes` Wi-Fi and open **http://192.168.4.1/control**.
Set each of Forest, Farm and City as **Upstream** or **Downstream** of the reservoir.
Changes appear on the child game within about 2 seconds; downstream cards are grey but tappable and explain how to move the place upstream.
Settings are stored in ESP32 NVS and survive reboots. By default, all places are upstream.

- `GET /api/zones` returns a JSON map of boolean zone availability.
- `POST /api/zones` with `zone=forest|farm|city&side=upstream|downstream` updates a place.
- The control page is rendered by the ESP32 with standard HTML forms, requiring no JavaScript; this fixes an iPhone Safari issue where it stayed at Connecting. Tap Upstream or Downstream to save and refresh the page.\n- The control page has no extra authentication beyond the Wi-Fi password; keep the URL with facilitators.
- After modifying `docs/index.html`, run `python3 tools/build.py`, then re-upload Arduino firmware.
- The page is now stored uncompressed in flash to serve the updated game directly. This adds around 40 KB flash usage compared with gzip, but avoids filesystem setup.

## TP15 pump integration — choose protocol deliberately

**Important:** The user's TP15(US) reports **TPAP**, not KLAP, in `kasa discover`. It was successfully controlled locally from a Mac using the Python `tapo` package with `ApiClient(...).p100(IP)`, including ON/OFF. The older ESP32 `tapo-esp32` library uses **KLAP**; **do not upload it expecting this TPAP plug to respond**. TPAP cannot be enabled by changing an IP address or credentials. Direct ESP32 TPAP has **not** been implemented. Current code has two explicitly selected backends:

- `TAPO_CONTROL_MODE 0` — disabled (default if no local config).
- `TAPO_CONTROL_MODE 1` — original experimental KLAP library; only use with verified KLAP-compatible hardware. Requires the `tapo_device.h`, `tapo_protocol.h`, `tapo_cipher.h` headers from [omegahiro/tapo-esp32](https://github.com/omegahiro/tapo-esp32).
- `TAPO_CONTROL_MODE 3` — **experimental native TPAP**: `tpap_direct.h` implements TPAP suite 1 / AES-128-CCM SPAKE2+ and routes ON/OFF from ESP32 directly to plug. **Code has not been compiled for Feather ESP32 V2 nor tested against TP15.** The subset supports `pake:[2]` user password login and two `password_shadow` transforms (`passwd_id` 2 = SHA-1, 4 = raw), but rejects other `extra_crypt` variants, setup/default passcodes, and unsupported cipher suites. A failed ON or OFF is possible, and it must never be treated as a safety controller.
- `TAPO_CONTROL_MODE 2` — **TPAP bridge**: ESP32 calls a small authenticated HTTP service on a Mac, which controls TP15 using the **already verified** Python `tapo` `p100()` API. No KLAP headers are needed for this mode.

### TPAP bridge setup (mode 2)

1. Keep TP15 in Tapo App on its current Berkeley-IoT Wi-Fi. On the Mac, install `python3 -m pip install --upgrade tapo`. The Mac can be on eduroam because its local TPAP control was already tested successfully.
2. In the **same terminal session**, set `TAPO_USERNAME`, `TAPO_PASSWORD` and `TAPO_IP` to the exact values that worked with your previous `test_tapo.py`. Also set a long random `BRIDGE_TOKEN` (e.g., `python3 -c "import secrets; print(secrets.token_urlsafe(32))"`); do not put it into GitHub.
3. Start the Mac bridge with `python3 tools/tapo_tpap_bridge.py`. It listens on port **8765**. Keep the Mac awake and allow incoming connections in the macOS firewall if prompted. The script also requests OFF after 10 seconds, in bridge mode only.
4. Copy `firmware/WatershedHeroes/tapo_config.example.h` to `tapo_config.h` beside the .ino file. Set `TAPO_CONTROL_MODE 2`, `TAPO_WIFI_SSID`/`TAPO_WIFI_PASSWORD` for the network the **ESP32** can join, `TAPO_BRIDGE_URL` to `http://MAC_IP_REACHABLE_FROM_ESP32:8765`, and `TAPO_BRIDGE_TOKEN` to the same secret. In mode 2 the ESP32 does **not** need the TP-Link login or plug IP.
5. Confirm that the ESP32 can route to the Mac. This is **not guaranteed** on Berkeley's separated campus networks. ESP32 may require IoT MAC registration, and eduroam-to-IoT reachability does not necessarily imply the reverse. If campus routing blocks it, use a personal permitted Wi-Fi network with inter-client traffic allowed, or use the Tapo app manually.
6. With the TP15 **unplugged from the pump**, upload the firmware using Arduino ESP32 3.x + Adafruit NeoPixel. Join ESP32's `WatershedHeroes` AP (password `savethelake`) on the iPad; open `http://192.168.4.1/control`. Try Bring Water Up / Pump OFF and observe TP15 LED or a safe test load. Do not use water/pump for initial tests.

**Safety:** This is prototype software, not a verified hardware safety controller. Mac sleeping/crashing, Wi-Fi loss, power failures or rejected OFF commands can leave the TP15 ON, even with the app's manual controls. Configure the Tapo **built-in Auto-Off Timer** to the shortest suitable duration and use a GFCI outlet and physical/manual shutdown. Ensure the pump remains submerged. The 10-second timer is not a guarantee; the response code 202 only means queued, not switched ON. The bridge's HTTP token travels over unencrypted local HTTP, so only use it on a trusted, isolated network.

**Scope of testing:** The Mac `p100()` TP15 connection and ON/OFF were confirmed by the user. The new HTTP bridge, ESP32-to-Mac route, ESP32 build and end-to-end pump timing are **not yet tested**.

API: `GET /api/pump` reports software state; `POST /api/pump` with `action=on`/`off` requests switching; `/control` presents facilitator controls.

## Native ESP32 → TP15 (experimental prototype)

The selected target is **native TPAP**, without Mac or Matter. The prototype now contains a complete candidate exchange path rather than a disabled scaffold:

- `tpap_direct.h`: TPAP `discover` (including announced HTTP/TLS port), `pake_register`, password_shadow 2/4 credential derivation, P-256 SPAKE2+ computations via ESP32 mbedTLS, `pake_share`, confirmation verification, HKDF key derivation, AES-128-CCM encrypted `set_device_info`, and sequence/tag verification.
- `WatershedHeroes.ino`: `TAPO_CONTROL_MODE 3` uses `TpapDirect.begin()`, `on()`, and `off()` in the existing FreeRTOS pump worker. The pump stays on until manually stopped. A communication failure can leave it running. An uncertain ON is followed by a status read only. Only a requested stop is retried. No Mac needed.
- `tapo_config.h` (local, Git-ignored): ESP32 school's IoT Wi-Fi SSID/password; `TAPO_CONTROL_MODE 3`; TP15 local IP; TP-Link username and password. `TAPO_BRIDGE_URL` and `TAPO_BRIDGE_TOKEN` are ignored in mode 3.

**Important limitations:** This is an *initial port*, not a proven controller. The TPAP reference also supports multiple cipher suites, `extra_crypt` credentials, MAC-derived passcodes and different account hashes that are not yet implemented here. On unsupported handshake the code reports the reason and does not intentionally send power-on. Actual success, compiled memory footprint, correct TP15 authentication variant and transport framing must be checked against the physical device. Requires installing `ArduinoJson` (v7) in addition to `Adafruit NeoPixel` and esp32 by Espressif 3.x. No ESP32 hardware/compiler is available to this build environment, so **no build or physical success is claimed**.

**Testing, without running the pump:** keep the pump UNPLUGGED from TP15. Install ArduinoJson v7, select Adafruit Feather ESP32 V2, fill local `tapo_config.h` and compile. Upload, open serial monitor at 115200, inspect connection status, and use `/control` to trigger ON followed by OFF. The plug's LED should change. Paste the *exact* compiler or `TPAP direct error:` output if a protocol branch is unsupported. Do not paste passwords or tokens.

**Real pump safety:** TP15's built-in Auto-Off must be enabled, GFCI used, submersible pump kept underwater; software timeouts and Wi-Fi OFF retries do **not** guarantee de-energization. The test must be done with no motor attached until switching is verified.
