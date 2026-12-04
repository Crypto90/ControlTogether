#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The desktop's console and game computer drawings (gui/res/console-*.svg, gc-*.svg) for the Android
app's start page: their paths as Kotlin (ui/ConsoleArt.kt), drawn there as the desktop draws them
(the light under the body: on, standby, off). Run again when a drawing changes:

    python3 mobile/android/art/console-art.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[3]
RES = ROOT / "gui" / "res"
OUT = ROOT / "mobile/android/app/src/main/java/net/gamernova/controltogether/ui/ConsoleArt.kt"

NAMES = ["console-ps5", "console-ps4"] + sorted(p.stem for p in RES.glob("gc-*.svg"))


def drawing(name):
    svg = (RES / f"{name}.svg").read_text()
    vb = [float(v) for v in re.search(r'viewBox="([^"]+)"', svg).group(1).split()]
    parts = {}
    for tag in re.findall(r"<path\b[^>]*>", svg, re.S):
        pid = re.search(r'\bid="([^"]+)"', tag).group(1)
        d = " ".join(re.search(r'\bd="([^"]+)"', tag, re.S).group(1).split())
        style = re.search(r'\bstyle="([^"]*)"', tag)
        style = style.group(1) if style else ""
        fill = re.search(r"fill:(#[0-9a-fA-F]{6})", style)
        even = "evenodd" in style
        parts[pid] = (d, fill.group(1) if fill else "#000000", even)
    return vb, parts


def kt_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("$", "\\$") + '"'


lines = [
    "// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL",
    "// Made by mobile/android/art/console-art.py from gui/res: do not edit by hand.",
    "package net.gamernova.controltogether.ui",
    "",
    "/** A drawing's size (its viewBox), its lights by name with their colours, and its body. */",
    "internal class ArtDrawing(val width: Float, val height: Float, val lights: Map<String, Pair<String, Long>>, val body: String, val evenOdd: Boolean)",
    "",
    "internal val CONSOLE_ART: Map<String, ArtDrawing> = mapOf(",
]
for name in NAMES:
    vb, parts = drawing(name)
    body, _, even = parts["console"]
    lights = ", ".join(
        f'"{pid[len("light_"):]}" to ({kt_string(d)} to 0xFF{fill[1:].upper()})'
        for pid, (d, fill, _) in parts.items() if pid.startswith("light_"))
    lines.append(f'    "{name}" to ArtDrawing({vb[2]}f, {vb[3]}f, mapOf({lights}),')
    lines.append(f"        {kt_string(body)}, {'true' if even else 'false'}),")
lines.append(")")
OUT.write_text("\n".join(lines) + "\n")
print("wrote", OUT.relative_to(ROOT), "with", ", ".join(NAMES))
