# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
SVG path data as moves, lines, cubic curves and closes (absolute; arcs and quadratics as cubic
curves), and those as SwiftUI path code: what console-art.py and ui-icons.py share.
"""
import math
import re

NUMBER = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
ARGS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "A": 7, "Z": 0}


class _Scanner:
    """Reads path data: commands, numbers and an arc's flags (which may stand without a space: "0 0110 10")."""

    def __init__(self, d):
        self.d = d
        self.i = 0

    def skip(self):
        while self.i < len(self.d) and (self.d[self.i].isspace() or self.d[self.i] == ","):
            self.i += 1

    def done(self):
        self.skip()
        return self.i >= len(self.d)

    def command(self):
        self.skip()
        if self.i < len(self.d) and self.d[self.i].upper() in ARGS:
            self.i += 1
            return self.d[self.i - 1]
        return None

    def number(self):
        self.skip()
        m = NUMBER.match(self.d, self.i)
        if not m:
            raise ValueError(f"a number expected at {self.i}: {self.d[self.i:self.i + 12]!r}")
        self.i = m.end()
        return float(m.group(0))

    def flag(self):
        self.skip()
        if self.i < len(self.d) and self.d[self.i] in "01":
            self.i += 1
            return float(self.d[self.i - 1])
        raise ValueError(f"an arc flag expected at {self.i}")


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
        return math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)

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
    sc = _Scanner(d)
    out = []
    cmd = None
    x = y = 0.0
    sx = sy = 0.0  # where the subpath started
    last_c = None  # the last curve's second control point (for S)
    last_q = None  # the last quadratic's control point (for T)
    while not sc.done():
        c = sc.command()
        if c is not None:
            cmd = c
        elif cmd is None:
            raise ValueError("path data starts without a command")
        elif cmd.upper() == "Z":
            raise ValueError("numbers after Z")
        up = cmd.upper()
        rel = cmd != up
        if up == "Z":
            out.append(("Z",))
            x, y = sx, sy
            last_c = last_q = None
            continue
        if up == "A":
            a = [sc.number(), sc.number(), sc.number(), sc.flag(), sc.flag(), sc.number(), sc.number()]
        else:
            a = [sc.number() for _ in range(ARGS[up])]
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
    """The body of a function that returns the path (with the file's m, l, c helpers on Path)."""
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
    """The same as SVG path data again (to hold a conversion beside its drawing)."""
    return " ".join(s[0] + " " + " ".join(num(v) for v in s[1:]) for s in segs)


def ident(name):
    return re.sub(r"[-_](\w)", lambda m: m.group(1).upper(), name)
