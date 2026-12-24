#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The OBS overlay (gui/res/overlay/index.html) over the game, as the README shows it: the overlay's
own page, served from this computer the way the app's overlay server serves it
(gui/src/overlayserver.cpp), with the session of the app's pictures (Alex hosts for Nova, Leo
and Mia, qml/org/streetpea/chiaking/Chiaki.qml) handed in for its feed. Chrome without a
window takes the page with a see-through background, and the game picture goes under it.

    python3 scripts/appshot/obs.py docs/images/screenshots/obs-overlay.jpg
"""

import json
import os
import subprocess
import sys
import tempfile
import threading
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlparse

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OVERLAY = ROOT / "gui" / "res" / "overlay"
DATA = HERE / "data"
CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
SKINS = sorted(p.name for p in (OVERLAY / "cryptopad" / "templates").iterdir() if p.is_dir())

# what the overlay's settings are as they come (OverlayServer::ConfigJson)
CONFIG = {"players": True, "pads": True, "combined": True, "skin": "auto", "scale": 30, "layout": "row",
          "cams": True, "voice": False, "battery": True, "notices": True, "chat": True, "style": "transparent",
          "free": False, "combined_x": 0.0, "combined_y": 1.0, "skins": SKINS,
          **{f"p{slot}_{axis}": -1.0 for slot in range(17) for axis in "xy"}}


def pad(b=0, l2=0, r2=0, lx=0, ly=0, rx=0, ry=0):
    return {"b": b, "l2": l2, "r2": r2, "lx": lx, "ly": ly, "rx": rx, "ry": ry}


def player(slot, name, controller, colour, battery, **extra):
    """A player as StreamSession::OverlayState writes one."""
    return {"slot": slot, "name": name, "host": slot == 0, "you": slot == 0, "canControl": True, "inControl": True,
            "controller": controller, "battery": battery, "avatar": name.lower(), "look": "colour",
            "lookColour": colour, "skin": "", "voice": True, "muted": False, "camera": False, "talking": False,
            "pad": pad(), **extra}


# the moment of the in-game picture (playing.jpg): Alex runs and holds R2, Nova jumps, Leo looks
# around, Mia opens the map
STATE = {
    "active": True, "mixMode": 0,
    "players": [
        player(0, "Alex", 1, "PS5 (galactic purple)", 90, pad=pad(r2=210, lx=21000, ly=-9000)),
        player(1, "Nova", 1, "PS5 (starlight blue)", 70, camera=True, cam=1, talking=True, pad=pad(b=1)),
        player(2, "Leo", 2, "PS5 (sterling silver)", 55, pad=pad(rx=-16000, ry=4000)),
        player(3, "Mia", 4, "PS5 (cosmic red)", 40, camera=True, cam=1, pad=pad(b=8)),
    ],
    "combined": pad(b=9, r2=210, lx=21000, ly=-9000, rx=-16000, ry=4000),
    "console_shape": "ds",
}
CHAT = [
    {"key": "m4", "slot": 3, "name": "Mia", "host": False, "text": "on it! I'm in the browser on my tablet 😄", "time": 0},
    {"key": "m5", "slot": 1, "name": "Nova", "host": False, "text": "@Alex jump on three", "time": 0},
]

# The page's feed (gui/res/overlay/feed.js), handed in without a connection: it sends the config, the
# session and the chat once (an empty chat first: what came before the page stays out)
FAKE_FEED = """<script>
class Feed {
  constructor() {
    this.handlers = {};
    setTimeout(() => {
      this.send('config', %s);
      this.send('state', %s);
      this.send('chat', []);
      setTimeout(() => this.send('chat', %s), 50);
    }, 50);
  }
  addEventListener(kind, handler) { (this.handlers[kind] = this.handlers[kind] || []).push(handler); }
  send(kind, value) { for (const h of this.handlers[kind] || []) h({ data: JSON.stringify(value) }); }
  cam(img, slot) { if (slot !== null) img.src = `/cam/${slot}.jpg`; }
  voice() {}
}
window.psrptFeed = () => new Feed();
</script>
""" % (json.dumps(CONFIG), json.dumps(STATE), json.dumps(CHAT))


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, body, kind, status=200):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def file(self, path):
        types = {".html": "text/html; charset=utf-8", ".css": "text/css", ".js": "text/javascript", ".svg": "image/svg+xml",
                 ".png": "image/png", ".webp": "image/webp", ".jpg": "image/jpeg", ".ttf": "font/ttf"}
        if not path.is_file():
            return self.send(b"Not found", "text/plain", 404)
        self.send(path.read_bytes(), types.get(path.suffix, "application/octet-stream"))

    def do_GET(self):
        path = unquote(urlparse(self.path).path)
        if ".." in path:
            return self.send(b"Not found", "text/plain", 404)
        if path in ("/", "/index.html"):
            html = (OVERLAY / "index.html").read_text(encoding="utf-8")
            html = html.replace('<script src="/feed.js"></script>', FAKE_FEED, 1)
            return self.send(html.encode(), "text/html; charset=utf-8")
        if path in ("/overlay.css", "/overlay.js", "/pad.js", "/twitch.css", "/twitch.js"):
            return self.file(OVERLAY / path[1:])
        if path == "/config":
            return self.send(json.dumps(CONFIG).encode(), "application/json")
        if path in ("/twitch/data", "/state"):
            return self.send(json.dumps(STATE if path == "/state" else {}).encode(), "application/json")
        if path == "/fonts/PlusJakartaSans.ttf":
            return self.file(ROOT / "gui" / "res" / "fonts" / "PlusJakartaSans.ttf")
        if path.startswith("/avatar/"):
            return self.file(DATA / "people" / (path[8:] + ".jpg"))
        if path.startswith("/cam/"):
            return self.file(DATA / "cams" / (path[5:].split(".")[0] + ".jpg"))
        if path.startswith("/pad/"):
            # /pad/<skin>/index.html: CryptoPad's page with the overlay's pad.js in place of its scripts
            # (OverlayServer::ServePad); /pad/<skin>/static/...: its pictures
            skin, _, rest = path[5:].partition("/")
            if skin not in SKINS:
                return self.send(b"Unknown skin", "text/plain", 404)
            if rest in ("", "index.html"):
                html = (OVERLAY / "cryptopad" / "templates" / skin / "index.html").read_text(encoding="utf-8")
                script, end = html.find("<script"), html.rfind("</body>")
                if script >= 0 and end > script:
                    html = html[:script] + '<script src="/pad.js"></script>\n' + html[end:]
                return self.send(html.encode(), "text/html; charset=utf-8")
            if rest.startswith("static/"):
                return self.file(OVERLAY / "cryptopad" / rest)
        self.send(b"Not found", "text/plain", 404)


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    port = server.server_address[1]
    with tempfile.TemporaryDirectory() as tmp:
        page = Path(tmp) / "overlay.png"
        # OBS's canvas: 1920 x 1080, the page see-through over the game
        subprocess.run([CHROME, "--headless=new", "--hide-scrollbars", "--force-device-scale-factor=1",
                        "--default-background-color=00000000", f"--user-data-dir={tmp}/profile",
                        "--window-size=1920,1080", "--virtual-time-budget=5000", f"--screenshot={page}",
                        f"http://127.0.0.1:{port}/"],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        server.shutdown()
        for out in sys.argv[1:]:
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(DATA / "game" / "tower.jpg"), "-i", str(page),
                            "-filter_complex", "[0]scale=1920:1080[g];[g][1]overlay=0:0,scale=1600:900",
                            "-q:v", "3", out], check=True)
            print(out)


if __name__ == "__main__":
    main()
