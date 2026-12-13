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

## TP15 pump experiment (local KLAP, not Matter)

The child home screen has **Bring Water Up**. The facilitator's **/control** page has Bring Water Up and Pump OFF. A start request aims for a **10-second pulse**, followed by an OFF request. **This is not a hardware fail-safe**: if the ESP32 resets, wireless networking fails, or the plug rejects the OFF command, power can remain ON. TP15 officially supports an **Auto-Off Timer**: enable it in the Tapo App's device settings and set a short duration appropriate to your water setup (e.g., 1 minute if offered). This is an independent backup to the 10-second ESP32 OFF request. Keep the native Tapo app as an additional manual backup.

**TP15 is not tested with the ESP32 KLAP library.** The integration is conditional: without the three upstream library files or local credentials, the rest of the game still builds; the pump status is `not_configured`.

1. Install TP-Link **Tapo App**. Sign in/create TP-Link ID and add **TP15** to a normal 2.4 GHz Wi-Fi network; verify ON/OFF from the app with a low-risk load first. Go to **Me → Third-Party Services → Third-Party Compatibility** and enable it. Record TP15 hardware and firmware versions.
2. Connect ESP32 to **the same network**. Avoid guest/campus Wi-Fi with client isolation. The ESP32 still creates its own `WatershedHeroes` AP (WiFi AP+STA).
3. Determine TP15's local IP using the Tapo app/router client list. Reserve its IP in the router if possible.
4. On Mac, verify control with `python-kasa` (supported TP15 firmware only). Local control may still fail for newer unsupported firmware/protocol variants.
5. Copy `tapo_config.example.h` to **`tapo_config.h`** beside the .ino and fill Wi-Fi SSID/password, TP15 IP, Tapo account email/password. `tapo_config.h` is ignored by Git; do not share it or commit credentials.
6. Download these three files from [omegahiro/tapo-esp32](https://github.com/omegahiro/tapo-esp32) into `firmware/WatershedHeroes/`: `tapo_device.h`, `tapo_protocol.h`, `tapo_cipher.h`. This project does not redistribute unlicensed upstream code.
7. Upload `WatershedHeroes.ino` with Arduino IDE's ESP32 board package 3.x. Join `WatershedHeroes` on the iPad. Open `http://192.168.4.1/control`, inspect pump status, then tap Bring Water Up. The game has the same button.

API: `GET /api/pump` provides software-reported state, `POST /api/pump` with `action=on` or `action=off` queues an asynchronous command. Responses 202 mean *queued*, not that hardware power is confirmed. The KLAP library returns a boolean for command success, but there is no independent flow/current sensor. Pump and switching gear must remain dry, protected by a GFCI outlet. Do not run the submersible pump dry.
