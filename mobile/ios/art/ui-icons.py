#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The desktop's line icons (gui/res/ui/*.svg, 24 x 24, drawn with a round line or filled) for the iOS
app: their shapes as SwiftUI paths (ControlTogether/UiIcons.swift), drawn by CtIcon (Theme.swift) as
the desktop draws them. As the Android app's mobile/android/art/ui-icons.py. Run again when an icon
changes or another one is needed (ICONS below):

    python3 mobile/ios/art/ui-icons.py

With --svg DIR it also writes each icon back as an SVG of its moves, lines and curves alone, to hold
beside the desktop's (the same picture, or the conversion went wrong).
"""
import pathlib
import re
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from svgpath import ident, num, segments, svg_d, swift_path  # noqa: E402 (next to this script)

ROOT = pathlib.Path(__file__).resolve().parents[3]
UI = ROOT / "gui" / "res" / "ui"
OUT = ROOT / "mobile/ios/ControlTogether/UiIcons.swift"

# The ones the start page uses, as the desktop's start page does
ICONS = ["people", "sliders", "play", "heart", "plus", "broadcast", "enter", "forward", "globe", "power",
         # Join and Host (JoinPage.swift, HostPage.swift)
         "back", "link", "search", "lock", "door", "eye", "chat", "monitor", "check", "shield", "browser", "moon", "tv",
         "refresh", "close", "minus", "chevron-down", "copy"]

# Settings: the sidebar's pages and the parts of its pages, as the desktop's SettingsView.qml
ICONS += [i for i in ["back", "search", "check", "chevron-down", "chevron-right", "monitor", "gauge", "speaker", "gamepad", "keyboard", "mic", "layers", "tv", "console", "copies", "info", "camera"] if i not in ICONS]

def attr(tag, name, default=None):
    m = re.search(r'(?:^|\s)' + name + r'="([^"]*)"', tag)
    return m.group(1) if m else default


def shapes(svg):
    """Each drawn element as path data, with the width of its line (0: filled)."""
    root = re.search(r"<svg\b[^>]*>", svg).group(0)
    stroke_w = float(attr(root, "stroke-width", "0") or 0) if attr(root, "stroke") not in (None, "none") else 0.0
    out = []
    for tag in re.findall(r"<(?:path|circle|rect|line|polyline|polygon|ellipse)\b[^>]*>", svg):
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
        else:  # polyline, polygon
            pts = attr(tag, "points").replace(",", " ").split()
            d = "M" + " L".join(f"{pts[i]} {pts[i + 1]}" for i in range(0, len(pts), 2)) + ("z" if kind == "polygon" else "")
        out.append((d, sw))
    return out


svg_dir = None
if "--svg" in sys.argv:
    svg_dir = pathlib.Path(sys.argv[sys.argv.index("--svg") + 1])
    svg_dir.mkdir(parents=True, exist_ok=True)

lines = [
    "// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL",
    "// Made by mobile/ios/art/ui-icons.py from gui/res/ui: do not edit by hand.",
    "//",
    "// The desktop's line icons in their 24 x 24 box: each shape drawn as a round line of its width, or",
    "// filled (width 0). CtIcon (Theme.swift) draws them.",
    "",
    "import SwiftUI",
    "",
    "struct IconShape {",
    "    let path: Path",
    "    /// The line's width in the 24 x 24 box; 0: filled.",
    "    let line: CGFloat",
    "}",
    "",
    "enum UiIconData {",
    "    static let icons: [String: [IconShape]] = [",
]
funcs = []
for name in ICONS:
    parts = shapes((UI / f"{name}.svg").read_text())
    items = []
    for i, (d, sw) in enumerate(parts):
        fn = f"{ident('icon-' + name)}{i + 1}"
        items.append(f"IconShape(path: {fn}(), line: {num(sw)})")
        funcs.append(f"    private static func {fn}() -> Path {{")
        funcs.extend(swift_path(segments(d)))
        funcs.append("    }")
        funcs.append("")
    lines.append(f'        "{name}": [{", ".join(items)}],')
    if svg_dir is not None:
        body = "".join(
            f'<path d="{svg_d(segments(d))}" '
            + (f'fill="none" stroke="#000" stroke-width="{num(sw)}" stroke-linecap="round" stroke-linejoin="round"/>' if sw else 'fill="#000"/>')
            for d, sw in parts)
        (svg_dir / f"{name}.svg").write_text(
            f'<svg xmlns="http://www.w3.org/2000/svg" width="240" height="240" viewBox="0 0 24 24">{body}</svg>\n')
lines.append("    ]")
lines.append("")
lines.extend(funcs)
lines.append("}")
lines.append("")
lines.append("private extension Path {")
lines.append("    mutating func m(_ x: CGFloat, _ y: CGFloat) { move(to: CGPoint(x: x, y: y)) }")
lines.append("    mutating func l(_ x: CGFloat, _ y: CGFloat) { addLine(to: CGPoint(x: x, y: y)) }")
lines.append("    mutating func c(_ x1: CGFloat, _ y1: CGFloat, _ x2: CGFloat, _ y2: CGFloat, _ x: CGFloat, _ y: CGFloat) {")
lines.append("        addCurve(to: CGPoint(x: x, y: y), control1: CGPoint(x: x1, y: y1), control2: CGPoint(x: x2, y: y2))")
lines.append("    }")
lines.append("}")
OUT.write_text("\n".join(lines) + "\n")
print("wrote", OUT.relative_to(ROOT), "with", ", ".join(ICONS))
