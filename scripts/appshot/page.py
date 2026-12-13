#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The web page's public rooms (web/), as the README and the website show it: the page served from
this computer, its list of public rooms (?rooms=, which the page takes on localhost only) answered
here with the same made-up rooms as the app's pictures (qml/org/streetpea/chiaking/Chiaki.qml),
and Chrome without a window taking the picture.

    python3 scripts/appshot/page.py docs/images/screenshots/web-rooms.jpg [<website>/img/app/web-rooms.webp]

A .jpg gets the page from the top to the first row of rooms (the README), a .webp the list of
rooms alone at 16:9 (the website's "Join a friend").
"""

import base64
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
WEB = ROOT / "web"
DATA = HERE / "data"
CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
# points; every point two pixels
WIDTH, HEIGHT = 1280, 1800


def proto():
    for line in (WEB / "js" / "proto.js").read_text(encoding="utf-8").splitlines():
        if line.startswith("export const PROTOCOL_VERSION ="):
            return int(line.split("=")[1].strip(" ;"))
    raise SystemExit("no PROTOCOL_VERSION in web/js/proto.js")


# a face is named by 16 hex digits on the list (psrpt_rooms.php): the people of data/people
FACES = {"nova": "0000000000000a01", "leo": "0000000000000a02", "mia": "0000000000000a03",
         "lena": "0000000000000a04", "ravi": "0000000000000a05"}


# The skins the made-up hosts play with: the project's own signed files, released ones only
SKINS = {"night-drive": "Night Drive", "velvet-crown": "Velvet Crown"}
SKIN_FILES = ROOT / "promo" / "skins" / "signed-2026-11-26"


def rooms(now):
    """The app's made-up rooms, in the list's own words (policy ask/watch/open, control all/turns/host/each)."""
    def room(n, title, host, game, console, lang, policy, control, players, most, initials, faces, picture,
             web=False, supporter=False, twitch=(), minutes=1, pad=None):
        return {"pad": pad, **{
            "id": f"{n:016x}", "title": title, "host": host, "game": game, "console": console, "lang": lang,
            "policy": policy, "control": control, "players": players, "max": most, "web": web,
            "invite": f"controltogether://-/demo{n}", "proto": proto(), "initials": "".join(initials),
            "faces": [FACES.get(f, "") for f in faces], "preview": now - 30, "picture_file": picture,
            "twitch": list(twitch), "supporter": supporter, "since": minutes * 60,
        }}
    return [
        room(1, "Late night boss practice", "Nova", "Hollow Crown", "ps5", "en", "open", "all", 3, 5, "NLM",
             ["nova", "leo", "mia"], "tower", web=True, supporter=True, twitch=["nova_plays"], minutes=42,
             pad={"kind": "skin", "id": "night-drive", "shape": "ds"}),
        room(2, "Couch co-op on a Sunday", "Lena", "Wild Grove", "xbox", "de", "watch", "turns", 3, 5, "LRA",
             ["lena", "ravi", ""], "grove", web=True, minutes=18,
             pad={"kind": "colour", "colour": "PS5", "own": "Xbox (white)", "shape": "xb"}),
        room(3, "First playthrough, be kind", "Kenji", "Astral Drift", "ps5", "en", "ask", "host", 2, 4, "KS",
             ["", ""], "astral", minutes=7, pad={"kind": "skin", "id": "velvet-crown", "shape": "ds"}),
        room(4, "Speedrun practice", "Ravi", "Neon Runner", "pc", "en", "ask", "each", 2, 4, "RO",
             ["ravi", ""], "runner", minutes=25),
        room(5, "Story night, all welcome", "Mia", "Hollow Crown", "ps4", "fr", "open", "all", 4, 4, "MJPE",
             ["mia", "", "", ""], "dusk", web=True, minutes=63,
             pad={"kind": "colour", "colour": "PS5 (nova pink)", "own": "PS4 (gold)", "shape": "ds4"}),
    ]


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(WEB), **kwargs)

    def log_message(self, *args):
        pass

    def send(self, body, kind):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/start":
            # the page as Mia left it: her name and picture kept, as the page keeps them (localStorage)
            face = base64.urlsafe_b64encode((DATA / "people" / "mia.jpg").read_bytes()).decode().rstrip("=")
            here = f"http://127.0.0.1:{self.server.server_address[1]}"
            page = f"/?rooms={here}/rooms.php&looks={here}/looks.php"
            script = (f"localStorage.setItem('psrpt.name','Mia');localStorage.setItem('psrpt.avatar','{face}');"
                      f"location.replace({json.dumps(page)});")
            return self.send(f"<!doctype html><script>{script}</script>".encode(), "text/html")
        if url.path == "/looks.php":
            # The looks server as the page asks it: the list's names, and a skin's signed file
            q = parse_qs(url.query)
            if "skin" in q and q["skin"][0] in SKINS:
                return self.send((SKIN_FILES / f"{q['skin'][0]}.psrptskin").read_bytes(), "application/octet-stream")
            return self.send(json.dumps({"v": 1, "ok": True, "looks": [],
                                         "skins": [{"id": k, "name": v} for k, v in SKINS.items()]}).encode(), "application/json")
        if url.path != "/rooms.php":
            return super().do_GET()
        q = parse_qs(url.query)
        listed = rooms(self.server.started)
        if "preview" in q:
            found = next((r for r in listed if r["id"] == q["preview"][0]), None)
            return self.send((DATA / "rooms" / f"{found['picture_file']}.jpg").read_bytes(), "image/jpeg")
        if "face" in q:
            name = next((k for k, v in FACES.items() if v == q.get("h", [""])[0]), "")
            return self.send((DATA / "people" / f"{name}.jpg").read_bytes(), "image/jpeg")
        for r in listed:
            r.pop("picture_file")
        self.send(json.dumps({"ok": True, "rooms": listed, "poll": 60000}).encode(), "application/json")


# What each picture shows of the page, in points (x, y, width, height): the README the page from
# the top to the first row of rooms, the website's door (16:9) the list of rooms near enough to read
CROPS = {"readme": (0, 0, 1280, 1140), "website": (20, 662, 832, 468)}


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.started = int(time.time())
    threading.Thread(target=server.serve_forever, daemon=True).start()
    port = server.server_address[1]
    page = f"http://127.0.0.1:{port}/start"
    with tempfile.TemporaryDirectory() as tmp:
        shot = Path(tmp) / "page.png"
        subprocess.run([CHROME, "--headless=new", "--hide-scrollbars", "--force-device-scale-factor=2",
                        f"--user-data-dir={tmp}/profile", f"--window-size={WIDTH},{HEIGHT}",
                        "--virtual-time-budget=6000", f"--screenshot={shot}", page],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        server.shutdown()
        for out in sys.argv[1:]:
            out = Path(out)
            x, y, w, h = CROPS["website" if out.suffix == ".webp" else "readme"]
            cut = Path(tmp) / f"cut-{out.stem}.png"
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(shot), "-vf", f"crop={2 * w}:{2 * h}:{2 * x}:{2 * y}",
                            str(cut)], check=True)
            if out.suffix == ".webp":
                subprocess.run(["cwebp", "-quiet", "-q", "82", "-resize", "1600", "0", str(cut), "-o", str(out)], check=True)
            elif out.suffix == ".jpg":
                subprocess.run(["sips", "-Z", "1600", "-s", "format", "jpeg", "-s", "formatOptions", "86", str(cut),
                                "--out", str(out)], check=True, stdout=subprocess.DEVNULL)
            else:
                shutil.copy(cut, out)
            print(out)


if __name__ == "__main__":
    main()
