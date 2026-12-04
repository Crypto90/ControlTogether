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
        "back": [IconShape(path: iconBack1(), line: 2.4)],
        "link": [IconShape(path: iconLink1(), line: 2.2), IconShape(path: iconLink2(), line: 2.2)],
        "search": [IconShape(path: iconSearch1(), line: 2.4), IconShape(path: iconSearch2(), line: 2.4)],
        "lock": [IconShape(path: iconLock1(), line: 2), IconShape(path: iconLock2(), line: 2)],
        "door": [IconShape(path: iconDoor1(), line: 2), IconShape(path: iconDoor2(), line: 2)],
        "eye": [IconShape(path: iconEye1(), line: 2), IconShape(path: iconEye2(), line: 2)],
        "chat": [IconShape(path: iconChat1(), line: 2)],
        "monitor": [IconShape(path: iconMonitor1(), line: 2), IconShape(path: iconMonitor2(), line: 2)],
        "check": [IconShape(path: iconCheck1(), line: 3.2)],
        "shield": [IconShape(path: iconShield1(), line: 2)],
        "browser": [IconShape(path: iconBrowser1(), line: 2), IconShape(path: iconBrowser2(), line: 2)],
        "moon": [IconShape(path: iconMoon1(), line: 2)],
        "tv": [IconShape(path: iconTv1(), line: 2), IconShape(path: iconTv2(), line: 2)],
        "refresh": [IconShape(path: iconRefresh1(), line: 2.3), IconShape(path: iconRefresh2(), line: 2.3)],
        "close": [IconShape(path: iconClose1(), line: 2.4)],
        "minus": [IconShape(path: iconMinus1(), line: 3)],
        "chevron-down": [IconShape(path: iconChevronDown1(), line: 2.4)],
        "copy": [IconShape(path: iconCopy1(), line: 2.3), IconShape(path: iconCopy2(), line: 2.3)],
        "chevron-right": [IconShape(path: iconChevronRight1(), line: 2)],
        "gauge": [IconShape(path: iconGauge1(), line: 2), IconShape(path: iconGauge2(), line: 2)],
        "speaker": [IconShape(path: iconSpeaker1(), line: 2), IconShape(path: iconSpeaker2(), line: 2)],
        "gamepad": [IconShape(path: iconGamepad1(), line: 1.9), IconShape(path: iconGamepad2(), line: 1.9), IconShape(path: iconGamepad3(), line: 1.9)],
        "keyboard": [IconShape(path: iconKeyboard1(), line: 2), IconShape(path: iconKeyboard2(), line: 2)],
        "mic": [IconShape(path: iconMic1(), line: 2), IconShape(path: iconMic2(), line: 2)],
        "layers": [IconShape(path: iconLayers1(), line: 2), IconShape(path: iconLayers2(), line: 2)],
        "console": [IconShape(path: iconConsole1(), line: 2), IconShape(path: iconConsole2(), line: 2)],
        "copies": [IconShape(path: iconCopies1(), line: 2), IconShape(path: iconCopies2(), line: 2)],
        "info": [IconShape(path: iconInfo1(), line: 2), IconShape(path: iconInfo2(), line: 2)],
        "camera": [IconShape(path: iconCamera1(), line: 2), IconShape(path: iconCamera2(), line: 2)],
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

    private static func iconBack1() -> Path {
        var p = Path()
        p.m(19, 12)
        p.l(5, 12)
        p.m(11, 18)
        p.l(5, 12)
        p.l(11, 6)
        return p
    }

    private static func iconLink1() -> Path {
        var p = Path()
        p.m(10, 14)
        p.c(10.75183, 14.76343, 11.77852, 15.19331, 12.85, 15.19331)
        p.c(13.92148, 15.19331, 14.94817, 14.76343, 15.7, 14)
        p.l(18.7, 11)
        p.c(20.27401, 9.42599, 20.27401, 6.87401, 18.7, 5.3)
        p.c(17.12599, 3.72599, 14.57401, 3.72599, 13, 5.3)
        p.l(12, 6.3)
        return p
    }

    private static func iconLink2() -> Path {
        var p = Path()
        p.m(14, 10)
        p.c(13.24817, 9.23657, 12.22148, 8.80669, 11.15, 8.80669)
        p.c(10.07852, 8.80669, 9.05183, 9.23657, 8.3, 10)
        p.l(5.3, 13)
        p.c(3.72599, 14.57401, 3.72599, 17.12599, 5.3, 18.7)
        p.c(6.87401, 20.27401, 9.42599, 20.27401, 11, 18.7)
        p.l(12, 17.7)
        return p
    }

    private static func iconSearch1() -> Path {
        var p = Path()
        p.m(4, 11)
        p.c(4, 14.86599, 7.13401, 18, 11, 18)
        p.c(14.86599, 18, 18, 14.86599, 18, 11)
        p.c(18, 7.13401, 14.86599, 4, 11, 4)
        p.c(7.13401, 4, 4, 7.13401, 4, 11)
        p.closeSubpath()
        return p
    }

    private static func iconSearch2() -> Path {
        var p = Path()
        p.m(20, 20)
        p.l(16.5, 16.5)
        return p
    }

    private static func iconLock1() -> Path {
        var p = Path()
        p.m(7, 11)
        p.l(17, 11)
        p.c(18.38071, 11, 19.5, 12.11929, 19.5, 13.5)
        p.l(19.5, 18.5)
        p.c(19.5, 19.88071, 18.38071, 21, 17, 21)
        p.l(7, 21)
        p.c(5.61929, 21, 4.5, 19.88071, 4.5, 18.5)
        p.l(4.5, 13.5)
        p.c(4.5, 12.11929, 5.61929, 11, 7, 11)
        p.closeSubpath()
        return p
    }

    private static func iconLock2() -> Path {
        var p = Path()
        p.m(8, 11)
        p.l(8, 7.5)
        p.c(8, 5.29086, 9.79086, 3.5, 12, 3.5)
        p.c(14.20914, 3.5, 16, 5.29086, 16, 7.5)
        p.l(16, 11)
        return p
    }

    private static func iconDoor1() -> Path {
        var p = Path()
        p.m(5, 21)
        p.l(5, 4.5)
        p.c(5, 3.67157, 5.67157, 3, 6.5, 3)
        p.l(17.5, 3)
        p.c(18.32843, 3, 19, 3.67157, 19, 4.5)
        p.l(19, 21)
        p.m(3, 21)
        p.l(21, 21)
        return p
    }

    private static func iconDoor2() -> Path {
        var p = Path()
        p.m(14.5, 12)
        p.l(14.51, 12)
        return p
    }

    private static func iconEye1() -> Path {
        var p = Path()
        p.m(2, 12)
        p.c(2, 12, 5.6, 5, 12, 5)
        p.c(18.4, 5, 22, 12, 22, 12)
        p.c(22, 12, 18.4, 19, 12, 19)
        p.c(5.6, 19, 2, 12, 2, 12)
        p.closeSubpath()
        return p
    }

    private static func iconEye2() -> Path {
        var p = Path()
        p.m(9, 12)
        p.c(9, 13.65685, 10.34315, 15, 12, 15)
        p.c(13.65685, 15, 15, 13.65685, 15, 12)
        p.c(15, 10.34315, 13.65685, 9, 12, 9)
        p.c(10.34315, 9, 9, 10.34315, 9, 12)
        p.closeSubpath()
        return p
    }

    private static func iconChat1() -> Path {
        var p = Path()
        p.m(4, 5)
        p.l(20, 5)
        p.c(20.55228, 5, 21, 5.44772, 21, 6)
        p.l(21, 16)
        p.c(21, 16.55228, 20.55228, 17, 20, 17)
        p.l(9, 17)
        p.l(4, 21)
        p.l(4, 6)
        p.c(4, 5.44772, 4.44772, 5, 5, 5)
        p.closeSubpath()
        return p
    }

    private static func iconMonitor1() -> Path {
        var p = Path()
        p.m(4.5, 4)
        p.l(19.5, 4)
        p.c(20.60457, 4, 21.5, 4.89543, 21.5, 6)
        p.l(21.5, 15)
        p.c(21.5, 16.10457, 20.60457, 17, 19.5, 17)
        p.l(4.5, 17)
        p.c(3.39543, 17, 2.5, 16.10457, 2.5, 15)
        p.l(2.5, 6)
        p.c(2.5, 4.89543, 3.39543, 4, 4.5, 4)
        p.closeSubpath()
        return p
    }

    private static func iconMonitor2() -> Path {
        var p = Path()
        p.m(8, 21)
        p.l(16, 21)
        p.m(12, 17)
        p.l(12, 21)
        return p
    }

    private static func iconCheck1() -> Path {
        var p = Path()
        p.m(20, 6)
        p.l(9, 17)
        p.l(4, 12)
        return p
    }

    private static func iconShield1() -> Path {
        var p = Path()
        p.m(12, 3)
        p.l(4.5, 6)
        p.l(4.5, 12)
        p.c(4.5, 16.4, 7.7, 20.2, 12, 21)
        p.c(16.3, 20.2, 19.5, 16.4, 19.5, 12)
        p.l(19.5, 6)
        p.closeSubpath()
        return p
    }

    private static func iconBrowser1() -> Path {
        var p = Path()
        p.m(5.5, 4)
        p.l(18.5, 4)
        p.c(19.88071, 4, 21, 5.11929, 21, 6.5)
        p.l(21, 17.5)
        p.c(21, 18.88071, 19.88071, 20, 18.5, 20)
        p.l(5.5, 20)
        p.c(4.11929, 20, 3, 18.88071, 3, 17.5)
        p.l(3, 6.5)
        p.c(3, 5.11929, 4.11929, 4, 5.5, 4)
        p.closeSubpath()
        return p
    }

    private static func iconBrowser2() -> Path {
        var p = Path()
        p.m(3, 9)
        p.l(21, 9)
        p.m(6.5, 6.5)
        p.l(6.51, 6.5)
        p.m(9.5, 6.5)
        p.l(9.51, 6.5)
        return p
    }

    private static func iconMoon1() -> Path {
        var p = Path()
        p.m(20, 14.5)
        p.c(18.58591, 17.80935, 15.13612, 19.76713, 11.56986, 19.28417)
        p.c(8.0036, 18.80121, 5.19879, 15.9964, 4.71583, 12.43014)
        p.c(4.23287, 8.86388, 6.19065, 5.41409, 9.5, 4)
        p.c(6.60051, 6.89949, 6.60051, 11.60051, 9.5, 14.5)
        p.c(12.39949, 17.39949, 17.10051, 17.39949, 20, 14.5)
        p.closeSubpath()
        return p
    }

    private static func iconTv1() -> Path {
        var p = Path()
        p.m(4.5, 4)
        p.l(19.5, 4)
        p.c(20.60457, 4, 21.5, 4.89543, 21.5, 6)
        p.l(21.5, 15)
        p.c(21.5, 16.10457, 20.60457, 17, 19.5, 17)
        p.l(4.5, 17)
        p.c(3.39543, 17, 2.5, 16.10457, 2.5, 15)
        p.l(2.5, 6)
        p.c(2.5, 4.89543, 3.39543, 4, 4.5, 4)
        p.closeSubpath()
        return p
    }

    private static func iconTv2() -> Path {
        var p = Path()
        p.m(8, 21)
        p.l(16, 21)
        p.m(12, 17)
        p.l(12, 21)
        return p
    }

    private static func iconRefresh1() -> Path {
        var p = Path()
        p.m(20, 11)
        p.c(19.58955, 7.56926, 17.02292, 4.7897, 13.6357, 4.10771)
        p.c(10.24847, 3.42572, 6.80615, 4.99542, 5.1, 8)
        p.m(4, 4)
        p.l(4, 8)
        p.l(8, 8)
        return p
    }

    private static func iconRefresh2() -> Path {
        var p = Path()
        p.m(4, 13)
        p.c(4.41045, 16.43074, 6.97708, 19.2103, 10.3643, 19.89229)
        p.c(13.75153, 20.57428, 17.19385, 19.00458, 18.9, 16)
        p.m(20, 20)
        p.l(20, 16)
        p.l(16, 16)
        return p
    }

    private static func iconClose1() -> Path {
        var p = Path()
        p.m(6, 6)
        p.l(18, 18)
        p.m(18, 6)
        p.l(6, 18)
        return p
    }

    private static func iconMinus1() -> Path {
        var p = Path()
        p.m(5, 12)
        p.l(19, 12)
        return p
    }

    private static func iconChevronDown1() -> Path {
        var p = Path()
        p.m(6, 9)
        p.l(12, 15)
        p.l(18, 9)
        return p
    }

    private static func iconCopy1() -> Path {
        var p = Path()
        p.m(11.5, 9)
        p.l(18.5, 9)
        p.c(19.88071, 9, 21, 10.11929, 21, 11.5)
        p.l(21, 18.5)
        p.c(21, 19.88071, 19.88071, 21, 18.5, 21)
        p.l(11.5, 21)
        p.c(10.11929, 21, 9, 19.88071, 9, 18.5)
        p.l(9, 11.5)
        p.c(9, 10.11929, 10.11929, 9, 11.5, 9)
        p.closeSubpath()
        return p
    }

    private static func iconCopy2() -> Path {
        var p = Path()
        p.m(5, 15)
        p.l(5, 5.5)
        p.c(5, 4.11929, 6.11929, 3, 7.5, 3)
        p.l(15, 3)
        return p
    }

    private static func iconChevronRight1() -> Path {
        var p = Path()
        p.m(9, 6)
        p.l(15, 12)
        p.l(9, 18)
        return p
    }

    private static func iconGauge1() -> Path {
        var p = Path()
        p.m(4, 18)
        p.c(2.04845, 14.21344, 3.0189, 9.5773, 6.3253, 6.89136)
        p.c(9.63169, 4.20541, 14.36831, 4.20541, 17.6747, 6.89136)
        p.c(20.9811, 9.5773, 21.95155, 14.21344, 20, 18)
        return p
    }

    private static func iconGauge2() -> Path {
        var p = Path()
        p.m(12, 14)
        p.l(16, 9)
        return p
    }

    private static func iconSpeaker1() -> Path {
        var p = Path()
        p.m(4, 9)
        p.l(4, 15)
        p.l(8, 15)
        p.l(13, 19)
        p.l(13, 5)
        p.l(8, 9)
        p.closeSubpath()
        return p
    }

    private static func iconSpeaker2() -> Path {
        var p = Path()
        p.m(16.5, 8.5)
        p.c(18.40571, 10.44422, 18.40571, 13.55578, 16.5, 15.5)
        p.m(19, 6)
        p.c(22.3056, 9.31706, 22.3056, 14.68294, 19, 18)
        return p
    }

    private static func iconGamepad1() -> Path {
        var p = Path()
        p.m(7, 7)
        p.l(17, 7)
        p.c(18.50161, 6.99969, 19.92386, 7.67428, 20.87368, 8.83733)
        p.c(21.8235, 10.00037, 22.20032, 11.52873, 21.9, 13)
        p.l(21.1, 17)
        p.c(20.90394, 17.99867, 20.14322, 18.79113, 19.15339, 19.02782)
        p.c(18.16357, 19.26452, 17.12664, 18.90194, 16.5, 18.1)
        p.l(14.8, 16)
        p.l(9.2, 16)
        p.l(7.5, 18.1)
        p.c(6.87336, 18.90194, 5.83643, 19.26452, 4.84661, 19.02782)
        p.c(3.85678, 18.79113, 3.09606, 17.99867, 2.9, 17)
        p.l(2.1, 13)
        p.c(1.79968, 11.52873, 2.1765, 10.00037, 3.12632, 8.83733)
        p.c(4.07614, 7.67428, 5.49839, 6.99969, 7, 7)
        p.closeSubpath()
        return p
    }

    private static func iconGamepad2() -> Path {
        var p = Path()
        p.m(8, 10.5)
        p.l(8, 13.5)
        p.m(6.5, 12)
        p.l(9.5, 12)
        return p
    }

    private static func iconGamepad3() -> Path {
        var p = Path()
        p.m(15.5, 11)
        p.l(15.51, 11)
        p.m(17.5, 13)
        p.l(17.51, 13)
        return p
    }

    private static func iconKeyboard1() -> Path {
        var p = Path()
        p.m(4.5, 6)
        p.l(19.5, 6)
        p.c(20.60457, 6, 21.5, 6.89543, 21.5, 8)
        p.l(21.5, 16)
        p.c(21.5, 17.10457, 20.60457, 18, 19.5, 18)
        p.l(4.5, 18)
        p.c(3.39543, 18, 2.5, 17.10457, 2.5, 16)
        p.l(2.5, 8)
        p.c(2.5, 6.89543, 3.39543, 6, 4.5, 6)
        p.closeSubpath()
        return p
    }

    private static func iconKeyboard2() -> Path {
        var p = Path()
        p.m(6, 10)
        p.l(6.01, 10)
        p.m(10, 10)
        p.l(10.01, 10)
        p.m(14, 10)
        p.l(14.01, 10)
        p.m(18, 10)
        p.l(18.01, 10)
        p.m(7, 14)
        p.l(17, 14)
        return p
    }

    private static func iconMic1() -> Path {
        var p = Path()
        p.m(12, 3)
        p.l(12, 3)
        p.c(13.65685, 3, 15, 4.34315, 15, 6)
        p.l(15, 11)
        p.c(15, 12.65685, 13.65685, 14, 12, 14)
        p.l(12, 14)
        p.c(10.34315, 14, 9, 12.65685, 9, 11)
        p.l(9, 6)
        p.c(9, 4.34315, 10.34315, 3, 12, 3)
        p.closeSubpath()
        return p
    }

    private static func iconMic2() -> Path {
        var p = Path()
        p.m(5, 11)
        p.c(5, 14.86599, 8.13401, 18, 12, 18)
        p.c(15.86599, 18, 19, 14.86599, 19, 11)
        p.m(12, 18)
        p.l(12, 21)
        return p
    }

    private static func iconLayers1() -> Path {
        var p = Path()
        p.m(12, 3)
        p.l(21, 8)
        p.l(12, 13)
        p.l(3, 8)
        p.closeSubpath()
        return p
    }

    private static func iconLayers2() -> Path {
        var p = Path()
        p.m(3, 13)
        p.l(12, 18)
        p.l(21, 13)
        return p
    }

    private static func iconConsole1() -> Path {
        var p = Path()
        p.m(10.5, 2.5)
        p.l(13.5, 2.5)
        p.c(14.88071, 2.5, 16, 3.61929, 16, 5)
        p.l(16, 17)
        p.c(16, 18.38071, 14.88071, 19.5, 13.5, 19.5)
        p.l(10.5, 19.5)
        p.c(9.11929, 19.5, 8, 18.38071, 8, 17)
        p.l(8, 5)
        p.c(8, 3.61929, 9.11929, 2.5, 10.5, 2.5)
        p.closeSubpath()
        return p
    }

    private static func iconConsole2() -> Path {
        var p = Path()
        p.m(6, 21.5)
        p.l(18, 21.5)
        return p
    }

    private static func iconCopies1() -> Path {
        var p = Path()
        p.m(6, 4)
        p.l(14, 4)
        p.c(15.10457, 4, 16, 4.89543, 16, 6)
        p.l(16, 14)
        p.c(16, 15.10457, 15.10457, 16, 14, 16)
        p.l(6, 16)
        p.c(4.89543, 16, 4, 15.10457, 4, 14)
        p.l(4, 6)
        p.c(4, 4.89543, 4.89543, 4, 6, 4)
        p.closeSubpath()
        return p
    }

    private static func iconCopies2() -> Path {
        var p = Path()
        p.m(8, 20)
        p.l(18, 20)
        p.c(19.10457, 20, 20, 19.10457, 20, 18)
        p.l(20, 8)
        return p
    }

    private static func iconInfo1() -> Path {
        var p = Path()
        p.m(3, 12)
        p.c(3, 16.97056, 7.02944, 21, 12, 21)
        p.c(16.97056, 21, 21, 16.97056, 21, 12)
        p.c(21, 7.02944, 16.97056, 3, 12, 3)
        p.c(7.02944, 3, 3, 7.02944, 3, 12)
        p.closeSubpath()
        return p
    }

    private static func iconInfo2() -> Path {
        var p = Path()
        p.m(12, 11)
        p.l(12, 16)
        p.m(12, 8)
        p.l(12.01, 8)
        return p
    }

    private static func iconCamera1() -> Path {
        var p = Path()
        p.m(4.5, 6)
        p.l(13.5, 6)
        p.c(14.88071, 6, 16, 7.11929, 16, 8.5)
        p.l(16, 15.5)
        p.c(16, 16.88071, 14.88071, 18, 13.5, 18)
        p.l(4.5, 18)
        p.c(3.11929, 18, 2, 16.88071, 2, 15.5)
        p.l(2, 8.5)
        p.c(2, 7.11929, 3.11929, 6, 4.5, 6)
        p.closeSubpath()
        return p
    }

    private static func iconCamera2() -> Path {
        var p = Path()
        p.m(16, 10)
        p.l(22, 7)
        p.l(22, 17)
        p.l(16, 14)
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
