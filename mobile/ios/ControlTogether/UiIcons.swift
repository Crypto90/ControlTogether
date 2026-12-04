// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Made by mobile/ios/art/ui-icons.py from gui/res/ui: do not edit by hand.
//
// The desktop's line icons in their 24 x 24 box: each shape drawn as a round line of its width, or
// filled (width 0). CtIcon (Theme.swift) draws them.

import SwiftUI

struct IconShape {
    let path: Path
    /// The line's width in the 24 x 24 box; 0: filled.
    let line: CGFloat
}

enum UiIconData {
    static let icons: [String: [IconShape]] = [
        "people": [IconShape(path: iconPeople1(), line: 2), IconShape(path: iconPeople2(), line: 2), IconShape(path: iconPeople3(), line: 2)],
        "sliders": [IconShape(path: iconSliders1(), line: 2), IconShape(path: iconSliders2(), line: 2), IconShape(path: iconSliders3(), line: 2), IconShape(path: iconSliders4(), line: 2)],
        "play": [IconShape(path: iconPlay1(), line: 0)],
        "heart": [IconShape(path: iconHeart1(), line: 0)],
        "plus": [IconShape(path: iconPlus1(), line: 3)],
        "broadcast": [IconShape(path: iconBroadcast1(), line: 2), IconShape(path: iconBroadcast2(), line: 2)],
        "enter": [IconShape(path: iconEnter1(), line: 2), IconShape(path: iconEnter2(), line: 2), IconShape(path: iconEnter3(), line: 2)],
        "forward": [IconShape(path: iconForward1(), line: 2.4)],
        "globe": [IconShape(path: iconGlobe1(), line: 2), IconShape(path: iconGlobe2(), line: 2)],
        "power": [IconShape(path: iconPower1(), line: 2.4), IconShape(path: iconPower2(), line: 2.4)],
    ]

    private static func iconPeople1() -> Path {
        var p = Path()
        p.m(5.5, 8)
        p.c(5.5, 9.933, 7.067, 11.5, 9, 11.5)
        p.c(10.933, 11.5, 12.5, 9.933, 12.5, 8)
        p.c(12.5, 6.067, 10.933, 4.5, 9, 4.5)
        p.c(7.067, 4.5, 5.5, 6.067, 5.5, 8)
        p.closeSubpath()
        return p
    }

    private static func iconPeople2() -> Path {
        var p = Path()
        p.m(2.5, 20)
        p.c(2.5, 16.41015, 5.41015, 13.5, 9, 13.5)
        p.c(12.58985, 13.5, 15.5, 16.41015, 15.5, 20)
        return p
    }

    private static func iconPeople3() -> Path {
        var p = Path()
        p.m(16, 4.6)
        p.c(17.56695, 4.98282, 18.66934, 6.38697, 18.66934, 8)
        p.c(18.66934, 9.61303, 17.56695, 11.01718, 16, 11.4)
        p.m(18, 14.4)
        p.c(20.09863, 15.49085, 21.43909, 17.63557, 21.5, 20)
        return p
    }

    private static func iconSliders1() -> Path {
        var p = Path()
        p.m(4, 6)
        p.l(13, 6)
        p.m(17, 6)
        p.l(20, 6)
        p.m(4, 12)
        p.l(7, 12)
        p.m(11, 12)
        p.l(20, 12)
        p.m(4, 18)
        p.l(15, 18)
        p.m(19, 18)
        p.l(20, 18)
        return p
    }

    private static func iconSliders2() -> Path {
        var p = Path()
        p.m(13, 6)
        p.c(13, 7.10457, 13.89543, 8, 15, 8)
        p.c(16.10457, 8, 17, 7.10457, 17, 6)
        p.c(17, 4.89543, 16.10457, 4, 15, 4)
        p.c(13.89543, 4, 13, 4.89543, 13, 6)
        p.closeSubpath()
        return p
    }

    private static func iconSliders3() -> Path {
        var p = Path()
        p.m(7, 12)
        p.c(7, 13.10457, 7.89543, 14, 9, 14)
        p.c(10.10457, 14, 11, 13.10457, 11, 12)
        p.c(11, 10.89543, 10.10457, 10, 9, 10)
        p.c(7.89543, 10, 7, 10.89543, 7, 12)
        p.closeSubpath()
        return p
    }

    private static func iconSliders4() -> Path {
        var p = Path()
        p.m(15, 18)
        p.c(15, 19.10457, 15.89543, 20, 17, 20)
        p.c(18.10457, 20, 19, 19.10457, 19, 18)
        p.c(19, 16.89543, 18.10457, 16, 17, 16)
        p.c(15.89543, 16, 15, 16.89543, 15, 18)
        p.closeSubpath()
        return p
    }

    private static func iconPlay1() -> Path {
        var p = Path()
        p.m(7, 4.5)
        p.l(7, 19.5)
        p.l(19, 12)
        p.closeSubpath()
        return p
    }

    private static func iconHeart1() -> Path {
        var p = Path()
        p.m(12, 20.5)
        p.c(12, 20.5, 4.4, 15.9, 2.7, 11.1)
        p.c(1.48497, 8.53188, 2.58188, 5.46503, 5.15, 4.25)
        p.c(7.71812, 3.03497, 10.78497, 4.13188, 12, 6.7)
        p.c(13.21503, 4.13188, 16.28188, 3.03497, 18.85, 4.25)
        p.c(21.41812, 5.46503, 22.51503, 8.53188, 21.3, 11.1)
        p.c(19.6, 15.9, 12, 20.5, 12, 20.5)
        p.closeSubpath()
        return p
    }

    private static func iconPlus1() -> Path {
        var p = Path()
        p.m(12, 5)
        p.l(12, 19)
        p.m(5, 12)
        p.l(19, 12)
        return p
    }

    private static func iconBroadcast1() -> Path {
        var p = Path()
        p.m(9.6, 12)
        p.c(9.6, 12.85744, 10.05744, 13.64974, 10.8, 14.07846)
        p.c(11.54256, 14.50718, 12.45744, 14.50718, 13.2, 14.07846)
        p.c(13.94256, 13.64974, 14.4, 12.85744, 14.4, 12)
        p.c(14.4, 10.67452, 13.32548, 9.6, 12, 9.6)
        p.c(10.67452, 9.6, 9.6, 10.67452, 9.6, 12)
        p.closeSubpath()
        return p
    }

    private static func iconBroadcast2() -> Path {
        var p = Path()
        p.m(7.8, 16.2)
        p.c(5.51314, 13.86694, 5.51314, 10.13306, 7.8, 7.8)
        p.m(16.2, 7.8)
        p.c(18.48686, 10.13306, 18.48686, 13.86694, 16.2, 16.2)
        p.m(4.9, 19.1)
        p.c(3.00687, 17.22233, 1.94202, 14.66638, 1.94202, 12)
        p.c(1.94202, 9.33362, 3.00687, 6.77767, 4.9, 4.9)
        p.m(19.1, 4.9)
        p.c(20.99313, 6.77767, 22.05798, 9.33362, 22.05798, 12)
        p.c(22.05798, 14.66638, 20.99313, 17.22233, 19.1, 19.1)
        return p
    }

    private static func iconEnter1() -> Path {
        var p = Path()
        p.m(15, 3)
        p.l(18, 3)
        p.c(19.10457, 3, 20, 3.89543, 20, 5)
        p.l(20, 19)
        p.c(20, 20.10457, 19.10457, 21, 18, 21)
        p.l(15, 21)
        return p
    }

    private static func iconEnter2() -> Path {
        var p = Path()
        p.m(10, 17)
        p.l(15, 12)
        p.l(10, 7)
        return p
    }

    private static func iconEnter3() -> Path {
        var p = Path()
        p.m(15, 12)
        p.l(3, 12)
        return p
    }

    private static func iconForward1() -> Path {
        var p = Path()
        p.m(5, 12)
        p.l(19, 12)
        p.m(13, 6)
        p.l(19, 12)
        p.l(13, 18)
        return p
    }

    private static func iconGlobe1() -> Path {
        var p = Path()
        p.m(3, 12)
        p.c(3, 16.97056, 7.02944, 21, 12, 21)
        p.c(16.97056, 21, 21, 16.97056, 21, 12)
        p.c(21, 7.02944, 16.97056, 3, 12, 3)
        p.c(7.02944, 3, 3, 7.02944, 3, 12)
        p.closeSubpath()
        return p
    }

    private static func iconGlobe2() -> Path {
        var p = Path()
        p.m(3, 12)
        p.l(21, 12)
        p.m(12, 3)
        p.c(16.36826, 8.20493, 16.36826, 15.79507, 12, 21)
        p.m(12, 3)
        p.c(7.63174, 8.20493, 7.63174, 15.79507, 12, 21)
        return p
    }

    private static func iconPower1() -> Path {
        var p = Path()
        p.m(12, 3)
        p.l(12, 11)
        return p
    }

    private static func iconPower2() -> Path {
        var p = Path()
        p.m(6.3, 6.8)
        p.c(3.211, 9.93667, 3.23674, 14.97968, 6.3576, 18.08465)
        p.c(9.47846, 21.18962, 14.52154, 21.18962, 17.6424, 18.08465)
        p.c(20.76326, 14.97968, 20.789, 9.93667, 17.7, 6.8)
        return p
    }

}

private extension Path {
    mutating func m(_ x: CGFloat, _ y: CGFloat) { move(to: CGPoint(x: x, y: y)) }
    mutating func l(_ x: CGFloat, _ y: CGFloat) { addLine(to: CGPoint(x: x, y: y)) }
    mutating func c(_ x1: CGFloat, _ y1: CGFloat, _ x2: CGFloat, _ y2: CGFloat, _ x: CGFloat, _ y: CGFloat) {
        addCurve(to: CGPoint(x: x, y: y), control1: CGPoint(x: x1, y: y1), control2: CGPoint(x: x2, y: y2))
    }
}
