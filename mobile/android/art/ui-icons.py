#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The desktop's line icons (gui/res/ui/*.svg, 24 x 24, drawn with a 2 px line or filled) for the
Android app: their shapes as Kotlin (ui/UiIcons.kt), drawn by CtIcon as the desktop draws them.
Run again when an icon changes or another one is needed (ICONS below):

    python3 mobile/android/art/ui-icons.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[3]
UI = ROOT / "gui" / "res" / "ui"
OUT = ROOT / "mobile/android/app/src/main/java/net/gamernova/controltogether/ui/UiIcons.kt"

# The ones the start page and its pages use, as the desktop's start page does
ICONS = ["people", "sliders", "play", "heart", "plus", "broadcast", "enter", "forward", "globe", "power", "key", "more",
         # Join and Host (JoinPage.kt, HostPage.kt)
         "back", "link", "search", "lock", "door", "eye", "chat", "monitor", "check", "shield", "browser", "moon", "tv",
         "refresh", "close", "minus", "chevron-down", "copy"]

# Settings: the sidebar's pages and the parts of its pages, as the desktop's SettingsView.qml
ICONS += [i for i in ["back", "search", "check", "chevron-down", "chevron-right", "monitor", "gauge", "speaker", "gamepad", "keyboard", "mic", "layers", "tv", "console", "copies", "info", "camera"] if i not in ICONS]

def attr(tag, name, default=None):
    m = re.search(r'\b' + name + r'="([^"]*)"', tag)
    return m.group(1) if m else default


def shapes(svg):
    """Each drawn element as path data, with whether it is a line (stroke) or filled."""
    root = re.search(r"<svg\b[^>]*>", svg).group(0)
    stroke_w = float(attr(root, "stroke-width", "0") or 0) if attr(root, "stroke") not in (None, "none") else 0.0
    out = []
    for tag in re.findall(r"<(?:path|circle|rect|line|polyline|ellipse)\b[^>]*>", svg):
        kind = re.match(r"<(\w+)", tag).group(1)
        own_fill = attr(tag, "fill")
        own_stroke = attr(tag, "stroke")
        sw = stroke_w
        if own_stroke is not None:
            sw = 0.0 if own_stroke == "none" else float(attr(tag, "stroke-width", attr(root, "stroke-width", "2")))
        if own_fill not in (None, "none") and own_stroke is None:
            sw = 0.0
        if kind == "path":
            d = " ".join(attr(tag, "d").split())
        elif kind == "circle":
            cx, cy, r = (float(attr(tag, k)) for k in ("cx", "cy", "r"))
            d = f"M{cx - r} {cy}a{r} {r} 0 1 0 {2 * r} 0a{r} {r} 0 1 0 {-2 * r} 0z"
        elif kind == "ellipse":
            cx, cy, rx, ry = (float(attr(tag, k)) for k in ("cx", "cy", "rx", "ry"))
            d = f"M{cx - rx} {cy}a{rx} {ry} 0 1 0 {2 * rx} 0a{rx} {ry} 0 1 0 {-2 * rx} 0z"
        elif kind == "rect":
            x, y = float(attr(tag, "x", "0")), float(attr(tag, "y", "0"))
            w, h = float(attr(tag, "width")), float(attr(tag, "height"))
            r = float(attr(tag, "rx", attr(tag, "ry", "0")) or 0)
            if r:
                d = (f"M{x + r} {y}h{w - 2 * r}a{r} {r} 0 0 1 {r} {r}v{h - 2 * r}a{r} {r} 0 0 1 {-r} {r}"
                     f"h{-(w - 2 * r)}a{r} {r} 0 0 1 {-r} {-r}v{-(h - 2 * r)}a{r} {r} 0 0 1 {r} {-r}z")
            else:
                d = f"M{x} {y}h{w}v{h}h{-w}z"
        elif kind == "line":
            d = f"M{attr(tag, 'x1')} {attr(tag, 'y1')}L{attr(tag, 'x2')} {attr(tag, 'y2')}"
        else:  # polyline
            pts = attr(tag, "points").replace(",", " ").split()
            d = "M" + " L".join(f"{pts[i]} {pts[i + 1]}" for i in range(0, len(pts), 2))
        out.append((d, sw))
    return out


def kt(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("$", "\\$") + '"'


lines = [
    "// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL",
    "// Made by mobile/android/art/ui-icons.py from gui/res/ui: do not edit by hand.",
    "package net.gamernova.controltogether.ui",
    "",
    "/** A shape of an icon: its path in the 24 x 24 box, drawn as a line of that width, or filled (0). */",
    "internal class IconShape(val path: String, val line: Float)",
    "",
    "internal val UI_ICONS: Map<String, List<IconShape>> = mapOf(",
]
for name in ICONS:
    parts = shapes((UI / f"{name}.svg").read_text())
    inner = ", ".join(f"IconShape({kt(d)}, {sw}f)" for d, sw in parts)
    lines.append(f'    "{name}" to listOf({inner}),')
lines.append(")")
OUT.write_text("\n".join(lines) + "\n")
print("wrote", OUT.relative_to(ROOT), "with", ", ".join(ICONS))
