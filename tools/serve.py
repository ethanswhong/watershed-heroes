#!/usr/bin/env python3
"""Try the website on a laptop without the ESP32.

    python3 tools/serve.py        then open http://localhost:8000

It pretends to be the ESP32: /api/lake and /api/ping work, and every lake change
is printed here, so you can see what the lights would do.
"""
import http.server
import json
import pathlib
import urllib.parse

WEB = pathlib.Path(__file__).resolve().parent.parent / "docs"
STATES = {"clear", "green", "verygreen", "hab", "party"}
zones = {"forest": True, "farm": True, "city": True}
lake = "clear"


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=str(WEB), **k)

    def do_POST(self):
        if urllib.parse.urlparse(self.path).path != "/api/zones":
            return self.reply(404, {"error": "not found"})
        count = int(self.headers.get("Content-Length", "0"))
        args = urllib.parse.parse_qs(self.rfile.read(count).decode())
        place, side = args.get("zone", [""])[0], args.get("side", [""])[0]
        if place not in zones or side not in ("upstream", "downstream"):
            return self.reply(400, {"error": "invalid zone or side"})
        zones[place] = side == "upstream"
        return self.reply(200, zones)

    def do_GET(self):
        global lake
        url = urllib.parse.urlparse(self.path)
        if url.path == "/api/zones":
            return self.reply(200, zones)
        if url.path in ("/api/lake", "/api/ping"):
            if url.path == "/api/lake":
                state = urllib.parse.parse_qs(url.query).get("state", [""])[0]
                if state not in STATES:
                    return self.reply(400, {"ok": False, "error": "bad state"})
                lake = state
                print(f"  LIGHTS -> {lake}", flush=True)
            return self.reply(200, {"ok": True, "lake": lake})
        return super().do_GET()

    def reply(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


if __name__ == "__main__":
    print("Watershed Heroes test server: http://localhost:8000  (Ctrl+C to stop)", flush=True)
    http.server.ThreadingHTTPServer(("", 8000), Handler).serve_forever()
