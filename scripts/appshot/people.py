#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The made-up people of the app's pictures (people.html): every player's picture into data/people/
and the webcams into data/cams/<slot>.jpg, as Chiaki.qml, page.py and obs.py use them. Run it
after a change to people.html or to who is who here:

    python3 scripts/appshot/people.py
"""

import os
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE / "data"
CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")

# name: which of the four rooms (0 a shelf, 1 a window with the moon, 2 a string of lights,
# 3 a ring of neon) and their colour, the colour of their controller where they have one
PEOPLE = {
    "alex": (0, "a77bff"),   # the host: galactic purple
    "nova": (1, "4fd0ff"),   # starlight blue
    "leo": (2, "3ddba4"),
    "mia": (3, "ff7ac3"),    # cosmic red, a pink room
    "lena": (1, "f5b942"),
    "ravi": (0, "ff8a5c"),
}
# the webcams of the session: Nova talks, Mia listens (data/cams/<slot>.jpg, the slot as in Chiaki.qml)
CAMS = {1: ("nova", 0.4), 3: ("mia", 0.0)}


def shoot(url, size, out, tmp):
    png = Path(tmp) / "shot.png"
    subprocess.run([CHROME, "--headless=new", "--hide-scrollbars", "--allow-file-access-from-files",
                    "--force-device-scale-factor=1", f"--user-data-dir={tmp}/profile", f"--window-size={size[0]},{size[1]}",
                    "--virtual-time-budget=1000", f"--screenshot={png}", url],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["sips", "-s", "format", "jpeg", "-s", "formatOptions", "90", str(png), "--out", str(out)],
                   check=True, stdout=subprocess.DEVNULL)
    print(out.relative_to(HERE))


def main():
    page = (HERE / "people.html").as_uri()
    (DATA / "people").mkdir(parents=True, exist_ok=True)
    (DATA / "cams").mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, (who, tint) in PEOPLE.items():
            shoot(f"{page}?who={who}&tint={tint}&shape=avatar", (512, 512), DATA / "people" / f"{name}.jpg", tmp)
        for slot, (name, talk) in CAMS.items():
            who, tint = PEOPLE[name]
            shoot(f"{page}?who={who}&tint={tint}&shape=cam&talk={talk}", (1280, 720), DATA / "cams" / f"{slot}.jpg", tmp)


if __name__ == "__main__":
    main()
