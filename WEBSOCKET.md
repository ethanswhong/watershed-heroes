# Ocean Baby GO WebSocket build

Open `firmware/WatershedHeroes/WatershedHeroes.ino` with its local ignored
`tapo_config.h`. Use the Adafruit Feather ESP32 V2 board and ESP32 core 3.3.3.
The IDF WebSocket server is included with this core.

Join the exhibit Wi-Fi and open http://192.168.4.1 in Safari. Reload after a
firmware change. The browser starts with HTTP and switches to
`ws://192.168.4.1:81/live` after the first valid snapshot. Other hostnames
use HTTP. The socket accepts up to four clients.

The server publishes pump status, zone placement and lighting command IDs
on change, with a heartbeat every 2.5 seconds. Light commands use the socket.
Pump commands always use the existing AP-only HTTP POST handler. Reconnection
never resends a pump POST. The pump still requires a manual stop.

After six seconds of socket silence, or two seconds without a light
acknowledgement, the client returns to HTTP and retries the socket with
backoff. Both paths require local Wi-Fi. The standalone LED worker can
complete a bloom while the tablet reconnects.

## Checks without starting the pump

- At 115200 baud look for `WS ready :81/live`, then `WS client joined`.
- The periodic `Health` line distinguishes associated AP devices from
  WebSocket clients. With one foreground game browser, expect `WS=1`.
- Try an incorrect answer, return home and check that the LEDs turn blue.
- Sleep and wake the tablet. Check the socket count again after reconnection.
- For the browser mock test, run `node tools/test_live.cjs` at the repo root
  with playwright-core available and CHROMIUM_PATH set to the Chromium executable.
