#!/usr/bin/env python3
"""TP15 TPAP bridge for Watershed Heroes. Mac must stay awake and reachable."""
import asyncio
import json
import os
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from tapo import ApiClient

HOST = os.environ.get("BRIDGE_HOST", "0.0.0.0")
PORT = int(os.environ.get("BRIDGE_PORT", "8765"))
TOKEN = os.environ.get("BRIDGE_TOKEN", "")
PULSE_SECONDS = int(os.environ.get("PUMP_SECONDS", "10"))
_required = ("TAPO_USERNAME", "TAPO_PASSWORD", "TAPO_IP")
if not TOKEN or any(not os.environ.get(k) for k in _required):
    raise SystemExit("Set BRIDGE_TOKEN, TAPO_USERNAME, TAPO_PASSWORD and TAPO_IP.")
if not (1 <= PULSE_SECONDS <= 30):
    raise SystemExit("PUMP_SECONDS must be 1..30")

lock = threading.Lock()
timer = None
running = False
last_error = ""
generation = 0

async def plug_command(on):
    client = ApiClient(os.environ["TAPO_USERNAME"], os.environ["TAPO_PASSWORD"])
    plug = await client.p100(os.environ["TAPO_IP"])
    if on:
        await plug.on()
    else:
        await plug.off()

def off_with_retries():
    global running, last_error
    for _ in range(3):
        try:
            asyncio.run(plug_command(False))
            running = False
            last_error = ""
            return True
        except Exception as err:
            last_error = type(err).__name__ + ": " + str(err)[:140]
            threading.Event().wait(1)
    return False

def scheduled_off(seq):
    with lock:
        if seq != generation:
            return
        ok = off_with_retries()
        print("AUTO OFF", "OK" if ok else "FAILED! Check Tapo app/Auto-Off.", flush=True)

class Handler(BaseHTTPRequestHandler):
    def respond(self, code, data):
        body = json.dumps(data).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/health":
            self.respond(200, {"server": "up"})  # Does not verify plug connectivity
        else:
            self.respond(404, {"error": "not found"})

    def do_POST(self):
        global timer, running, last_error, generation
        if self.headers.get("X-Watershed-Token", "") != TOKEN:
            self.respond(403, {"error": "forbidden"})
            return
        if self.path not in ("/pump/on", "/pump/off"):
            self.respond(404, {"error": "not found"})
            return
        if not lock.acquire(timeout=2):
            self.respond(503, {"error": "busy"})
            return
        try:
            if self.path == "/pump/off":
                generation += 1
                if timer:
                    timer.cancel()
                ok = off_with_retries()
            else:
                # Start the independent Mac-side timeout only on confirmed ON.
                try:
                    asyncio.run(plug_command(True))
                    ok = True
                    running = True
                    last_error = ""
                    generation += 1
                    if timer:
                        timer.cancel()
                    timer = threading.Timer(PULSE_SECONDS, scheduled_off, args=(generation,))
                    timer.daemon = True
                    timer.start()
                except Exception as err:
                    ok = False
                    last_error = type(err).__name__ + ": " + str(err)[:140]
                    # An ambiguous ON failure can still energize the plug.
                    generation += 1
                    if timer:
                        timer.cancel()
                    timer = threading.Timer(PULSE_SECONDS, scheduled_off, args=(generation,))
                    timer.daemon = True
                    timer.start()
            self.respond(200 if ok else 502, {"ok": ok, "requested": self.path,
                                               "reported_on": running,
                                               "error": last_error if not ok else ""})
        finally:
            lock.release()

if __name__ == "__main__":
    print(f"TPAP bridge listening at http://{HOST}:{PORT}; pulse={PULSE_SECONDS}s")
    print("Keep Mac awake. ENABLE TP15 built-in Auto-Off Timer as independent backup.")
    ThreadingHTTPServer((HOST, PORT), Handler).serve_forever()
