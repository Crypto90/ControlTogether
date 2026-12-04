#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The desktop's console and game computer drawings (gui/res/console-*.svg, gc-*.svg) for the iOS
app's start page: their paths as SwiftUI paths (ControlTogether/ConsoleArt.swift), drawn there as the
desktop draws them (the light under the body: on, standby, off). The paths' commands become moves,
lines and curves here (arcs as curves), so the app needs no SVG of its own. As the Android app's
mobile/android/art/console-art.py. Run again when a drawing changes:

    python3 mobile/ios/art/console-art.py

With --svg DIR it also writes each drawing back as an SVG of those moves, lines and curves alone, to
hold beside the desktop's (the same picture, or the conversion went wrong).
"""
import pathlib
import re
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from svgpath import ident, num, segments, svg_d, swift_path  # noqa: E402 (next to this script)

ROOT = pathlib.Path(__file__).resolve().parents[3]
RES = ROOT / "gui" / "res"
OUT = ROOT / "mobile/ios/ControlTogether/ConsoleArt.swift"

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


svg_dir = None
if "--svg" in sys.argv:
    svg_dir = pathlib.Path(sys.argv[sys.argv.index("--svg") + 1])
    svg_dir.mkdir(parents=True, exist_ok=True)

lines = [
    "// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL",
    "// Made by mobile/ios/art/console-art.py from gui/res: do not edit by hand.",
    "//",
    "// The desktop's console and game computer drawings: each one's size (its viewBox), its lights by",
    "// name with their colours, and its body (ConsoleGrid.swift draws one light under the body).",
    "",
    "import SwiftUI",
    "",
    "struct ArtDrawing {",
    "    let width: CGFloat",
    "    let height: CGFloat",
    "    /// \"on\", \"standby\", sometimes \"off\": the light's shape and colour.",
    "    let lights: [String: (path: Path, color: UInt32)]",
    "    let body: Path",
    "    let evenOdd: Bool",
    "}",
    "",
    "enum ConsoleArtData {",
    "    static let drawings: [String: ArtDrawing] = [",
]
funcs = []
for name in NAMES:
    vb, parts = drawing(name)
    body_d, _, even = parts["console"]
    base = ident(name)
    shapes = {}  # the same path data once (the lights differ in their colour)
    light_items = []
    for pid, (d, fill, _) in parts.items():
        if not pid.startswith("light_"):
            continue
        if d not in shapes:
            shapes[d] = f"{base}Light{len(shapes) + 1}"
        light_items.append(f'"{pid[len("light_"):]}": (path: {shapes[d]}(), color: 0x{fill[1:].upper()})')
    lines.append(f'        "{name}": ArtDrawing(width: {num(vb[2])}, height: {num(vb[3])},')
    lines.append(f"            lights: [{', '.join(light_items)}],")
    lines.append(f"            body: {base}Body(), evenOdd: {'true' if even else 'false'}),")
    for d, fn in shapes.items():
        funcs.append(f"    private static func {fn}() -> Path {{")
        funcs.extend(swift_path(segments(d)))
        funcs.append("    }")
        funcs.append("")
    funcs.append(f"    private static func {base}Body() -> Path {{")
    funcs.extend(swift_path(segments(body_d)))
    funcs.append("    }")
    funcs.append("")
    if svg_dir is not None:
        for pid, (d, fill, _) in parts.items():
            if not pid.startswith("light_"):
                continue
            light = pid[len("light_"):]
            (svg_dir / f"{name}-{light}.svg").write_text(
                f'<svg xmlns="http://www.w3.org/2000/svg" width="{vb[2] * 4}" height="{vb[3] * 4}" viewBox="{" ".join(num(v) for v in vb)}">'
                f'<path fill="{fill}" d="{svg_d(segments(d))}"/>'
                f'<path fill="#000000" fill-rule="{"evenodd" if even else "nonzero"}" d="{svg_d(segments(body_d))}"/></svg>\n')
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
print("wrote", OUT.relative_to(ROOT), "with", ", ".join(NAMES))
