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
import math
import pathlib
import re
import sys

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


# ---- SVG path data to moves, lines, cubic curves and closes (absolute)

TOKEN = re.compile(r"[MmLlHhVvCcSsQqTtAaZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
ARGS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "A": 7, "Z": 0}


def tokens(d):
    out = []
    for t in TOKEN.findall(d):
        out.append(t if t.isalpha() else float(t))
    return out


def arc_curves(x1, y1, rx, ry, phi, large, sweep, x2, y2):
    """An elliptical arc (SVG's endpoint form) as cubic curves, each at most a quarter turn."""
    if x1 == x2 and y1 == y2:
        return []
    rx, ry = abs(rx), abs(ry)
    if rx == 0 or ry == 0:
        return [("L", x2, y2)]
    cp, sp = math.cos(math.radians(phi)), math.sin(math.radians(phi))
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    x1p = cp * dx + sp * dy
    y1p = -sp * dx + cp * dy
    lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry)
    if lam > 1:
        s = math.sqrt(lam)
        rx, ry = rx * s, ry * s
    num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p
    den = rx * rx * y1p * y1p + ry * ry * x1p * x1p
    co = math.sqrt(max(0.0, num / den)) if den else 0.0
    if large == sweep:
        co = -co
    cxp = co * rx * y1p / ry
    cyp = -co * ry * x1p / rx
    cx = cp * cxp - sp * cyp + (x1 + x2) / 2
    cy = sp * cxp + cp * cyp + (y1 + y2) / 2

    def angle(ux, uy, vx, vy):
        a = math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)
        return a

    t1 = angle(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dt = angle((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not sweep and dt > 0:
        dt -= 2 * math.pi
    elif sweep and dt < 0:
        dt += 2 * math.pi
    n = max(1, int(math.ceil(abs(dt) / (math.pi / 2) - 1e-9)))
    step = dt / n
    k = 4 / 3 * math.tan(step / 4)
    out = []

    def point(t):
        ct, st = math.cos(t), math.sin(t)
        return (cx + rx * ct * cp - ry * st * sp, cy + rx * ct * sp + ry * st * cp)

    def deriv(t):
        ct, st = math.cos(t), math.sin(t)
        return (-rx * st * cp - ry * ct * sp, -rx * st * sp + ry * ct * cp)

    t = t1
    for i in range(n):
        a, b = t, t + step
        pa, pb = point(a), point(b)
        da, db = deriv(a), deriv(b)
        c1 = (pa[0] + k * da[0], pa[1] + k * da[1])
        c2 = (pb[0] - k * db[0], pb[1] - k * db[1])
        end = (x2, y2) if i == n - 1 else pb
        out.append(("C", c1[0], c1[1], c2[0], c2[1], end[0], end[1]))
        t = b
    return out


def segments(d):
    """The path as ("M", x, y), ("L", x, y), ("C", x1, y1, x2, y2, x, y), ("Z",), all absolute."""
    tk = tokens(d)
    out = []
    i = 0
    cmd = None
    x = y = 0.0
    sx = sy = 0.0  # where the subpath started
    last_c = None  # the last curve's second control point (for S)
    last_q = None  # the last quadratic's control point (for T)
    while i < len(tk):
        if isinstance(tk[i], str):
            cmd = tk[i]
            i += 1
        elif cmd is None:
            raise ValueError("path data starts without a command")
        up = cmd.upper()
        rel = cmd != up
        n = ARGS[up]
        if up == "Z":
            out.append(("Z",))
            x, y = sx, sy
            last_c = last_q = None
            continue
        a = tk[i:i + n]
        if len(a) < n or any(isinstance(v, str) for v in a):
            raise ValueError(f"command {cmd} without its {n} numbers")
        i += n
        ox, oy = (x, y) if rel else (0.0, 0.0)
        if up == "M":
            x, y = a[0] + ox, a[1] + oy
            sx, sy = x, y
            out.append(("M", x, y))
            cmd = "l" if rel else "L"  # the pairs after a move are lines
            last_c = last_q = None
        elif up == "L":
            x, y = a[0] + ox, a[1] + oy
            out.append(("L", x, y))
            last_c = last_q = None
        elif up == "H":
            x = a[0] + (x if rel else 0.0)
            out.append(("L", x, y))
            last_c = last_q = None
        elif up == "V":
            y = a[0] + (y if rel else 0.0)
            out.append(("L", x, y))
            last_c = last_q = None
        elif up == "C":
            c1 = (a[0] + ox, a[1] + oy)
            c2 = (a[2] + ox, a[3] + oy)
            x, y = a[4] + ox, a[5] + oy
            out.append(("C", c1[0], c1[1], c2[0], c2[1], x, y))
            last_c, last_q = c2, None
        elif up == "S":
            c1 = (2 * x - last_c[0], 2 * y - last_c[1]) if last_c else (x, y)
            c2 = (a[0] + ox, a[1] + oy)
            x, y = a[2] + ox, a[3] + oy
            out.append(("C", c1[0], c1[1], c2[0], c2[1], x, y))
            last_c, last_q = c2, None
        elif up in "QT":
            if up == "Q":
                q = (a[0] + ox, a[1] + oy)
                ex, ey = a[2] + ox, a[3] + oy
            else:
                q = (2 * x - last_q[0], 2 * y - last_q[1]) if last_q else (x, y)
                ex, ey = a[0] + ox, a[1] + oy
            c1 = (x + 2 / 3 * (q[0] - x), y + 2 / 3 * (q[1] - y))
            c2 = (ex + 2 / 3 * (q[0] - ex), ey + 2 / 3 * (q[1] - ey))
            x, y = ex, ey
            out.append(("C", c1[0], c1[1], c2[0], c2[1], x, y))
            last_c, last_q = None, q
        elif up == "A":
            ex, ey = a[5] + ox, a[6] + oy
            out.extend(arc_curves(x, y, a[0], a[1], a[2], a[3] != 0, a[4] != 0, ex, ey))
            x, y = ex, ey
            last_c = last_q = None
    return out


def num(v):
    s = f"{v:.5f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def swift_path(segs, indent="        "):
    lines = [f"{indent}var p = Path()"]
    for s in segs:
        if s[0] == "Z":
            lines.append(f"{indent}p.closeSubpath()")
        elif s[0] == "M":
            lines.append(f"{indent}p.m({num(s[1])}, {num(s[2])})")
        elif s[0] == "L":
            lines.append(f"{indent}p.l({num(s[1])}, {num(s[2])})")
        else:
            lines.append(f"{indent}p.c({', '.join(num(v) for v in s[1:])})")
    lines.append(f"{indent}return p")
    return lines


def svg_d(segs):
    out = []
    for s in segs:
        out.append(s[0] + " " + " ".join(num(v) for v in s[1:]))
    return " ".join(out)


def ident(name):
    return re.sub(r"[-_](\w)", lambda m: m.group(1).upper(), name)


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
