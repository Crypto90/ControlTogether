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
        "alert": [IconShape(path: iconAlert1(), line: 2), IconShape(path: iconAlert2(), line: 2)],
        "back": [IconShape(path: iconBack1(), line: 2.4)],
        "bell": [IconShape(path: iconBell1(), line: 2), IconShape(path: iconBell2(), line: 2)],
        "bell-off": [IconShape(path: iconBellOff1(), line: 2), IconShape(path: iconBellOff2(), line: 2), IconShape(path: iconBellOff3(), line: 2), IconShape(path: iconBellOff4(), line: 2)],
        "block": [IconShape(path: iconBlock1(), line: 2), IconShape(path: iconBlock2(), line: 2)],
        "broadcast": [IconShape(path: iconBroadcast1(), line: 2), IconShape(path: iconBroadcast2(), line: 2)],
        "browser": [IconShape(path: iconBrowser1(), line: 2), IconShape(path: iconBrowser2(), line: 2)],
        "calendar": [IconShape(path: iconCalendar1(), line: 2), IconShape(path: iconCalendar2(), line: 2), IconShape(path: iconCalendar3(), line: 2), IconShape(path: iconCalendar4(), line: 2)],
        "camera": [IconShape(path: iconCamera1(), line: 2), IconShape(path: iconCamera2(), line: 2)],
        "chat": [IconShape(path: iconChat1(), line: 2)],
        "check": [IconShape(path: iconCheck1(), line: 3.2)],
        "chevron-down": [IconShape(path: iconChevronDown1(), line: 2.4)],
        "chevron-right": [IconShape(path: iconChevronRight1(), line: 2)],
        "clip": [IconShape(path: iconClip1(), line: 2), IconShape(path: iconClip2(), line: 2), IconShape(path: iconClip3(), line: 2)],
        "clock": [IconShape(path: iconClock1(), line: 2), IconShape(path: iconClock2(), line: 2)],
        "close": [IconShape(path: iconClose1(), line: 2.4)],
        "cloud": [IconShape(path: iconCloud1(), line: 2)],
        "console": [IconShape(path: iconConsole1(), line: 2), IconShape(path: iconConsole2(), line: 2)],
        "copies": [IconShape(path: iconCopies1(), line: 2), IconShape(path: iconCopies2(), line: 2)],
        "copy": [IconShape(path: iconCopy1(), line: 2.3), IconShape(path: iconCopy2(), line: 2.3)],
        "door": [IconShape(path: iconDoor1(), line: 2), IconShape(path: iconDoor2(), line: 2)],
        "download": [IconShape(path: iconDownload1(), line: 2)],
        "enter": [IconShape(path: iconEnter1(), line: 2), IconShape(path: iconEnter2(), line: 2), IconShape(path: iconEnter3(), line: 2)],
        "external": [IconShape(path: iconExternal1(), line: 2)],
        "eye": [IconShape(path: iconEye1(), line: 2), IconShape(path: iconEye2(), line: 2)],
        "folder": [IconShape(path: iconFolder1(), line: 2)],
        "forward": [IconShape(path: iconForward1(), line: 2.4)],
        "fullscreen": [IconShape(path: iconFullscreen1(), line: 2)],
        "gamepad": [IconShape(path: iconGamepad1(), line: 1.9), IconShape(path: iconGamepad2(), line: 1.9), IconShape(path: iconGamepad3(), line: 1.9)],
        "gauge": [IconShape(path: iconGauge1(), line: 2), IconShape(path: iconGauge2(), line: 2)],
        "gift": [IconShape(path: iconGift1(), line: 2), IconShape(path: iconGift2(), line: 2), IconShape(path: iconGift3(), line: 2), IconShape(path: iconGift4(), line: 2), IconShape(path: iconGift5(), line: 2)],
        "globe": [IconShape(path: iconGlobe1(), line: 2), IconShape(path: iconGlobe2(), line: 2)],
        "hand-on": [IconShape(path: iconHandOn1(), line: 2.2)],
        "hash": [IconShape(path: iconHash1(), line: 2.2)],
        "headphones": [IconShape(path: iconHeadphones1(), line: 2), IconShape(path: iconHeadphones2(), line: 2), IconShape(path: iconHeadphones3(), line: 2)],
        "heart": [IconShape(path: iconHeart1(), line: 0)],
        "help": [IconShape(path: iconHelp1(), line: 2), IconShape(path: iconHelp2(), line: 2)],
        "home": [IconShape(path: iconHome1(), line: 2)],
        "info": [IconShape(path: iconInfo1(), line: 2), IconShape(path: iconInfo2(), line: 2)],
        "key": [IconShape(path: iconKey1(), line: 2), IconShape(path: iconKey2(), line: 2)],
        "keyboard": [IconShape(path: iconKeyboard1(), line: 2), IconShape(path: iconKeyboard2(), line: 2)],
        "layers": [IconShape(path: iconLayers1(), line: 2), IconShape(path: iconLayers2(), line: 2)],
        "leave": [IconShape(path: iconLeave1(), line: 2.3)],
        "link": [IconShape(path: iconLink1(), line: 2.2), IconShape(path: iconLink2(), line: 2.2)],
        "lock": [IconShape(path: iconLock1(), line: 2), IconShape(path: iconLock2(), line: 2)],
        "mic": [IconShape(path: iconMic1(), line: 2), IconShape(path: iconMic2(), line: 2)],
        "mic-off": [IconShape(path: iconMicOff1(), line: 2), IconShape(path: iconMicOff2(), line: 2)],
        "minus": [IconShape(path: iconMinus1(), line: 3)],
        "monitor": [IconShape(path: iconMonitor1(), line: 2), IconShape(path: iconMonitor2(), line: 2)],
        "moon": [IconShape(path: iconMoon1(), line: 2)],
        "more": [IconShape(path: iconMore1(), line: 0), IconShape(path: iconMore2(), line: 0), IconShape(path: iconMore3(), line: 0)],
        "motion": [IconShape(path: iconMotion1(), line: 2), IconShape(path: iconMotion2(), line: 2), IconShape(path: iconMotion3(), line: 2), IconShape(path: iconMotion4(), line: 2)],
        "music": [IconShape(path: iconMusic1(), line: 2), IconShape(path: iconMusic2(), line: 2), IconShape(path: iconMusic3(), line: 2), IconShape(path: iconMusic4(), line: 2)],
        "pause": [IconShape(path: iconPause1(), line: 0), IconShape(path: iconPause2(), line: 0)],
        "pencil": [IconShape(path: iconPencil1(), line: 2), IconShape(path: iconPencil2(), line: 2)],
        "people": [IconShape(path: iconPeople1(), line: 2), IconShape(path: iconPeople2(), line: 2), IconShape(path: iconPeople3(), line: 2)],
        "phone": [IconShape(path: iconPhone1(), line: 2), IconShape(path: iconPhone2(), line: 2)],
        "play": [IconShape(path: iconPlay1(), line: 0)],
        "plus": [IconShape(path: iconPlus1(), line: 3)],
        "power": [IconShape(path: iconPower1(), line: 2.4), IconShape(path: iconPower2(), line: 2.4)],
        "refresh": [IconShape(path: iconRefresh1(), line: 2.3), IconShape(path: iconRefresh2(), line: 2.3)],
        "remote-desktop": [IconShape(path: iconRemoteDesktop1(), line: 2), IconShape(path: iconRemoteDesktop2(), line: 2), IconShape(path: iconRemoteDesktop3(), line: 0)],
        "remove-person": [IconShape(path: iconRemovePerson1(), line: 2), IconShape(path: iconRemovePerson2(), line: 2)],
        "repeat": [IconShape(path: iconRepeat1(), line: 2), IconShape(path: iconRepeat2(), line: 2), IconShape(path: iconRepeat3(), line: 2), IconShape(path: iconRepeat4(), line: 2)],
        "repeat-one": [IconShape(path: iconRepeatOne1(), line: 2), IconShape(path: iconRepeatOne2(), line: 2), IconShape(path: iconRepeatOne3(), line: 2), IconShape(path: iconRepeatOne4(), line: 2), IconShape(path: iconRepeatOne5(), line: 2)],
        "reply": [IconShape(path: iconReply1(), line: 2), IconShape(path: iconReply2(), line: 2)],
        "search": [IconShape(path: iconSearch1(), line: 2.4), IconShape(path: iconSearch2(), line: 2.4)],
        "send": [IconShape(path: iconSend1(), line: 2.2), IconShape(path: iconSend2(), line: 2.2)],
        "shield": [IconShape(path: iconShield1(), line: 2)],
        "shuffle": [IconShape(path: iconShuffle1(), line: 2), IconShape(path: iconShuffle2(), line: 2), IconShape(path: iconShuffle3(), line: 2), IconShape(path: iconShuffle4(), line: 2), IconShape(path: iconShuffle5(), line: 2)],
        "skip": [IconShape(path: iconSkip1(), line: 0), IconShape(path: iconSkip2(), line: 0)],
        "skip-back": [IconShape(path: iconSkipBack1(), line: 0), IconShape(path: iconSkipBack2(), line: 0)],
        "sliders": [IconShape(path: iconSliders1(), line: 2), IconShape(path: iconSliders2(), line: 2), IconShape(path: iconSliders3(), line: 2), IconShape(path: iconSliders4(), line: 2)],
        "sparkle": [IconShape(path: iconSparkle1(), line: 2), IconShape(path: iconSparkle2(), line: 2), IconShape(path: iconSparkle3(), line: 2)],
        "speaker": [IconShape(path: iconSpeaker1(), line: 2), IconShape(path: iconSpeaker2(), line: 2)],
        "speaker-off": [IconShape(path: iconSpeakerOff1(), line: 2), IconShape(path: iconSpeakerOff2(), line: 2)],
        "stats": [IconShape(path: iconStats1(), line: 2)],
        "tablet": [IconShape(path: iconTablet1(), line: 2), IconShape(path: iconTablet2(), line: 2)],
        "trash": [IconShape(path: iconTrash1(), line: 2)],
        "tv": [IconShape(path: iconTv1(), line: 2), IconShape(path: iconTv2(), line: 2)],
        "upload": [IconShape(path: iconUpload1(), line: 2)],
        "wifi": [IconShape(path: iconWifi1(), line: 2), IconShape(path: iconWifi2(), line: 2), IconShape(path: iconWifi3(), line: 2), IconShape(path: iconWifi4(), line: 2)],
    ]

    private static func iconAlert1() -> Path {
        var p = Path()
        p.m(10.3, 4.2)
        p.l(2.6, 17.6)
        p.c(2.24547, 18.21386, 2.24237, 18.96953, 2.59186, 19.58628)
        p.c(2.94135, 20.20303, 3.5912, 20.58869, 4.3, 20.6)
        p.l(19.7, 20.6)
        p.c(20.4088, 20.58869, 21.05865, 20.20303, 21.40814, 19.58628)
        p.c(21.75763, 18.96953, 21.75453, 18.21386, 21.4, 17.6)
        p.l(13.7, 4.2)
        p.c(13.33532, 3.61157, 12.69228, 3.25357, 12, 3.25357)
        p.c(11.30772, 3.25357, 10.66468, 3.61157, 10.3, 4.2)
        p.closeSubpath()
        return p
    }

    private static func iconAlert2() -> Path {
        var p = Path()
        p.m(12, 9.5)
        p.l(12, 14)
        p.m(12, 17.2)
        p.l(12.01, 17.2)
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

    private static func iconBell1() -> Path {
        var p = Path()
        p.m(6, 9)
        p.c(6, 5.68629, 8.68629, 3, 12, 3)
        p.c(15.31371, 3, 18, 5.68629, 18, 9)
        p.c(18, 14, 20.5, 16.5, 20.5, 16.5)
        p.l(3.5, 16.5)
        p.c(3.5, 16.5, 6, 14, 6, 9)
        return p
    }

    private static func iconBell2() -> Path {
        var p = Path()
        p.m(10.3, 20)
        p.c(10.66468, 20.58843, 11.30772, 20.94643, 12, 20.94643)
        p.c(12.69228, 20.94643, 13.33532, 20.58843, 13.7, 20)
        return p
    }

    private static func iconBellOff1() -> Path {
        var p = Path()
        p.m(8.6, 4.1)
        p.c(10.42957, 2.84163, 12.80454, 2.69662, 14.77362, 3.72306)
        p.c(16.7427, 4.74949, 17.98387, 6.77951, 18, 9)
        p.c(18, 12.3, 18.7, 14.4, 19.5, 15.7)
        return p
    }

    private static func iconBellOff2() -> Path {
        var p = Path()
        p.m(6.3, 6.3)
        p.c(5.99489, 7.16523, 5.89226, 8.0889, 6, 9)
        p.c(6, 14, 3.5, 16.5, 3.5, 16.5)
        p.l(16.5, 16.5)
        return p
    }

    private static func iconBellOff3() -> Path {
        var p = Path()
        p.m(10.3, 20)
        p.c(10.66468, 20.58843, 11.30772, 20.94643, 12, 20.94643)
        p.c(12.69228, 20.94643, 13.33532, 20.58843, 13.7, 20)
        return p
    }

    private static func iconBellOff4() -> Path {
        var p = Path()
        p.m(3, 3)
        p.l(21, 21)
        return p
    }

    private static func iconBlock1() -> Path {
        var p = Path()
        p.m(3, 12)
        p.c(3, 16.97056, 7.02944, 21, 12, 21)
        p.c(16.97056, 21, 21, 16.97056, 21, 12)
        p.c(21, 7.02944, 16.97056, 3, 12, 3)
        p.c(7.02944, 3, 3, 7.02944, 3, 12)
        p.closeSubpath()
        return p
    }

    private static func iconBlock2() -> Path {
        var p = Path()
        p.m(5.6, 5.6)
        p.l(18.4, 18.4)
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

    private static func iconCalendar1() -> Path {
        var p = Path()
        p.m(6, 5)
        p.l(18, 5)
        p.c(19.65685, 5, 21, 6.34315, 21, 8)
        p.l(21, 18)
        p.c(21, 19.65685, 19.65685, 21, 18, 21)
        p.l(6, 21)
        p.c(4.34315, 21, 3, 19.65685, 3, 18)
        p.l(3, 8)
        p.c(3, 6.34315, 4.34315, 5, 6, 5)
        p.closeSubpath()
        return p
    }

    private static func iconCalendar2() -> Path {
        var p = Path()
        p.m(3, 10)
        p.l(21, 10)
        return p
    }

    private static func iconCalendar3() -> Path {
        var p = Path()
        p.m(8, 3)
        p.l(8, 7)
        return p
    }

    private static func iconCalendar4() -> Path {
        var p = Path()
        p.m(16, 3)
        p.l(16, 7)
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

    private static func iconCheck1() -> Path {
        var p = Path()
        p.m(20, 6)
        p.l(9, 17)
        p.l(4, 12)
        return p
    }

    private static func iconChevronDown1() -> Path {
        var p = Path()
        p.m(6, 9)
        p.l(12, 15)
        p.l(18, 9)
        return p
    }

    private static func iconChevronRight1() -> Path {
        var p = Path()
        p.m(9, 6)
        p.l(15, 12)
        p.l(9, 18)
        return p
    }

    private static func iconClip1() -> Path {
        var p = Path()
        p.m(3.2, 6.5)
        p.c(3.2, 8.0464, 4.4536, 9.3, 6, 9.3)
        p.c(7.5464, 9.3, 8.8, 8.0464, 8.8, 6.5)
        p.c(8.8, 4.9536, 7.5464, 3.7, 6, 3.7)
        p.c(4.4536, 3.7, 3.2, 4.9536, 3.2, 6.5)
        p.closeSubpath()
        return p
    }

    private static func iconClip2() -> Path {
        var p = Path()
        p.m(3.2, 17.5)
        p.c(3.2, 19.0464, 4.4536, 20.3, 6, 20.3)
        p.c(7.5464, 20.3, 8.8, 19.0464, 8.8, 17.5)
        p.c(8.8, 15.9536, 7.5464, 14.7, 6, 14.7)
        p.c(4.4536, 14.7, 3.2, 15.9536, 3.2, 17.5)
        p.closeSubpath()
        return p
    }

    private static func iconClip3() -> Path {
        var p = Path()
        p.m(8.4, 8)
        p.l(20, 17)
        p.m(8.4, 16)
        p.l(20, 7)
        return p
    }

    private static func iconClock1() -> Path {
        var p = Path()
        p.m(3, 12)
        p.c(3, 16.97056, 7.02944, 21, 12, 21)
        p.c(16.97056, 21, 21, 16.97056, 21, 12)
        p.c(21, 7.02944, 16.97056, 3, 12, 3)
        p.c(7.02944, 3, 3, 7.02944, 3, 12)
        p.closeSubpath()
        return p
    }

    private static func iconClock2() -> Path {
        var p = Path()
        p.m(12, 7)
        p.l(12, 12)
        p.l(15, 14)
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

    private static func iconCloud1() -> Path {
        var p = Path()
        p.m(7, 18)
        p.c(4.51472, 18.13807, 2.38807, 16.23528, 2.25, 13.75)
        p.c(2.11193, 11.26472, 4.01472, 9.13807, 6.5, 9)
        p.c(7.53283, 6.48353, 10.12938, 4.97673, 12.82671, 5.32856)
        p.c(15.52404, 5.68038, 17.64721, 7.8028, 18, 10.5)
        p.c(19.83867, 10.90115, 21.10676, 12.58768, 20.98158, 14.46544)
        p.c(20.85639, 16.34319, 19.37565, 17.84647, 17.5, 18)
        p.closeSubpath()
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

    private static func iconDownload1() -> Path {
        var p = Path()
        p.m(12, 4)
        p.l(12, 15)
        p.m(7, 10)
        p.l(12, 15)
        p.l(17, 10)
        p.m(5, 20)
        p.l(19, 20)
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

    private static func iconExternal1() -> Path {
        var p = Path()
        p.m(14, 4)
        p.l(20, 4)
        p.l(20, 10)
        p.m(20, 4)
        p.l(11, 13)
        p.m(18, 14)
        p.l(18, 19)
        p.c(18, 19.55228, 17.55228, 20, 17, 20)
        p.l(5, 20)
        p.c(4.44772, 20, 4, 19.55228, 4, 19)
        p.l(4, 7)
        p.c(4, 6.44772, 4.44772, 6, 5, 6)
        p.l(10, 6)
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

    private static func iconFolder1() -> Path {
        var p = Path()
        p.m(3, 7)
        p.c(3, 5.89543, 3.89543, 5, 5, 5)
        p.l(9, 5)
        p.l(11, 7)
        p.l(19, 7)
        p.c(20.10457, 7, 21, 7.89543, 21, 9)
        p.l(21, 17)
        p.c(21, 18.10457, 20.10457, 19, 19, 19)
        p.l(5, 19)
        p.c(3.89543, 19, 3, 18.10457, 3, 17)
        p.closeSubpath()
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

    private static func iconFullscreen1() -> Path {
        var p = Path()
        p.m(8, 3)
        p.l(5, 3)
        p.c(3.89543, 3, 3, 3.89543, 3, 5)
        p.l(3, 8)
        p.m(16, 3)
        p.l(19, 3)
        p.c(20.10457, 3, 21, 3.89543, 21, 5)
        p.l(21, 8)
        p.m(8, 21)
        p.l(5, 21)
        p.c(3.89543, 21, 3, 20.10457, 3, 19)
        p.l(3, 16)
        p.m(16, 21)
        p.l(19, 21)
        p.c(20.10457, 21, 21, 20.10457, 21, 19)
        p.l(21, 16)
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

    private static func iconGift1() -> Path {
        var p = Path()
        p.m(4.5, 8)
        p.l(19.5, 8)
        p.c(20.32843, 8, 21, 8.67157, 21, 9.5)
        p.l(21, 11.5)
        p.c(21, 12.32843, 20.32843, 13, 19.5, 13)
        p.l(4.5, 13)
        p.c(3.67157, 13, 3, 12.32843, 3, 11.5)
        p.l(3, 9.5)
        p.c(3, 8.67157, 3.67157, 8, 4.5, 8)
        p.closeSubpath()
        return p
    }

    private static func iconGift2() -> Path {
        var p = Path()
        p.m(5, 13)
        p.l(5, 19.5)
        p.c(5, 20.32843, 5.67157, 21, 6.5, 21)
        p.l(17.5, 21)
        p.c(18.32843, 21, 19, 20.32843, 19, 19.5)
        p.l(19, 13)
        return p
    }

    private static func iconGift3() -> Path {
        var p = Path()
        p.m(12, 8)
        p.l(12, 21)
        return p
    }

    private static func iconGift4() -> Path {
        var p = Path()
        p.m(12, 8)
        p.c(10.5, 4.5, 7.2, 3.6, 6.4, 5.4)
        p.c(5.6, 7.2, 8.8, 8, 12, 8)
        p.closeSubpath()
        return p
    }

    private static func iconGift5() -> Path {
        var p = Path()
        p.m(12, 8)
        p.c(13.5, 4.5, 16.8, 3.6, 17.6, 5.4)
        p.c(18.4, 7.2, 15.2, 8, 12, 8)
        p.closeSubpath()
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

    private static func iconHandOn1() -> Path {
        var p = Path()
        p.m(4, 9)
        p.l(16, 9)
        p.l(12.5, 5.5)
        p.m(20, 15)
        p.l(8, 15)
        p.l(11.5, 18.5)
        return p
    }

    private static func iconHash1() -> Path {
        var p = Path()
        p.m(9.5, 3.5)
        p.l(7.5, 20.5)
        p.m(16.5, 3.5)
        p.l(14.5, 20.5)
        p.m(4.5, 8.5)
        p.l(20.5, 8.5)
        p.m(3.5, 15.5)
        p.l(19.5, 15.5)
        return p
    }

    private static func iconHeadphones1() -> Path {
        var p = Path()
        p.m(3, 18)
        p.l(3, 12)
        p.c(3, 7.02944, 7.02944, 3, 12, 3)
        p.c(16.97056, 3, 21, 7.02944, 21, 12)
        p.l(21, 18)
        return p
    }

    private static func iconHeadphones2() -> Path {
        var p = Path()
        p.m(4.5, 14)
        p.l(5.5, 14)
        p.c(6.32843, 14, 7, 14.67157, 7, 15.5)
        p.l(7, 19.5)
        p.c(7, 20.32843, 6.32843, 21, 5.5, 21)
        p.l(4.5, 21)
        p.c(3.67157, 21, 3, 20.32843, 3, 19.5)
        p.l(3, 15.5)
        p.c(3, 14.67157, 3.67157, 14, 4.5, 14)
        p.closeSubpath()
        return p
    }

    private static func iconHeadphones3() -> Path {
        var p = Path()
        p.m(18.5, 14)
        p.l(19.5, 14)
        p.c(20.32843, 14, 21, 14.67157, 21, 15.5)
        p.l(21, 19.5)
        p.c(21, 20.32843, 20.32843, 21, 19.5, 21)
        p.l(18.5, 21)
        p.c(17.67157, 21, 17, 20.32843, 17, 19.5)
        p.l(17, 15.5)
        p.c(17, 14.67157, 17.67157, 14, 18.5, 14)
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

    private static func iconHelp1() -> Path {
        var p = Path()
        p.m(3, 12)
        p.c(3, 16.97056, 7.02944, 21, 12, 21)
        p.c(16.97056, 21, 21, 16.97056, 21, 12)
        p.c(21, 7.02944, 16.97056, 3, 12, 3)
        p.c(7.02944, 3, 3, 7.02944, 3, 12)
        p.closeSubpath()
        return p
    }

    private static func iconHelp2() -> Path {
        var p = Path()
        p.m(9.6, 9.3)
        p.c(9.95048, 8.08317, 11.15542, 7.32057, 12.40517, 7.52461)
        p.c(13.65491, 7.72865, 14.55473, 8.83489, 14.5, 10.1)
        p.c(14.5, 11.8, 12, 12.4, 12, 14)
        p.m(12, 17)
        p.l(12.01, 17)
        return p
    }

    private static func iconHome1() -> Path {
        var p = Path()
        p.m(3, 10.5)
        p.l(12, 3)
        p.l(21, 10.5)
        p.l(21, 20)
        p.c(21, 20.55228, 20.55228, 21, 20, 21)
        p.l(15, 21)
        p.l(15, 15)
        p.l(9, 15)
        p.l(9, 21)
        p.l(4, 21)
        p.c(3.44772, 21, 3, 20.55228, 3, 20)
        p.closeSubpath()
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

    private static func iconKey1() -> Path {
        var p = Path()
        p.m(4, 15)
        p.c(4, 17.20914, 5.79086, 19, 8, 19)
        p.c(10.20914, 19, 12, 17.20914, 12, 15)
        p.c(12, 12.79086, 10.20914, 11, 8, 11)
        p.c(5.79086, 11, 4, 12.79086, 4, 15)
        p.closeSubpath()
        return p
    }

    private static func iconKey2() -> Path {
        var p = Path()
        p.m(11, 12)
        p.l(20, 3)
        p.m(17, 6)
        p.l(20, 9)
        p.m(15, 8)
        p.l(17, 10)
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

    private static func iconLeave1() -> Path {
        var p = Path()
        p.m(15, 4)
        p.l(18, 4)
        p.c(19.10457, 4, 20, 4.89543, 20, 6)
        p.l(20, 18)
        p.c(20, 19.10457, 19.10457, 20, 18, 20)
        p.l(15, 20)
        p.m(10, 17)
        p.l(15, 12)
        p.l(10, 7)
        p.m(15, 12)
        p.l(3, 12)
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

    private static func iconMicOff1() -> Path {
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

    private static func iconMicOff2() -> Path {
        var p = Path()
        p.m(5, 11)
        p.c(5, 14.86599, 8.13401, 18, 12, 18)
        p.c(15.86599, 18, 19, 14.86599, 19, 11)
        p.m(12, 18)
        p.l(12, 21)
        p.m(3, 3)
        p.l(21, 21)
        return p
    }

    private static func iconMinus1() -> Path {
        var p = Path()
        p.m(5, 12)
        p.l(19, 12)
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

    private static func iconMore1() -> Path {
        var p = Path()
        p.m(3.2, 12)
        p.c(3.2, 12.99411, 4.00589, 13.8, 5, 13.8)
        p.c(5.99411, 13.8, 6.8, 12.99411, 6.8, 12)
        p.c(6.8, 11.00589, 5.99411, 10.2, 5, 10.2)
        p.c(4.00589, 10.2, 3.2, 11.00589, 3.2, 12)
        p.closeSubpath()
        return p
    }

    private static func iconMore2() -> Path {
        var p = Path()
        p.m(10.2, 12)
        p.c(10.2, 12.64308, 10.54308, 13.23731, 11.1, 13.55885)
        p.c(11.65692, 13.88038, 12.34308, 13.88038, 12.9, 13.55885)
        p.c(13.45692, 13.23731, 13.8, 12.64308, 13.8, 12)
        p.c(13.8, 11.35692, 13.45692, 10.76269, 12.9, 10.44115)
        p.c(12.34308, 10.11962, 11.65692, 10.11962, 11.1, 10.44115)
        p.c(10.54308, 10.76269, 10.2, 11.35692, 10.2, 12)
        p.closeSubpath()
        return p
    }

    private static func iconMore3() -> Path {
        var p = Path()
        p.m(17.2, 12)
        p.c(17.2, 12.99411, 18.00589, 13.8, 19, 13.8)
        p.c(19.99411, 13.8, 20.8, 12.99411, 20.8, 12)
        p.c(20.8, 11.00589, 19.99411, 10.2, 19, 10.2)
        p.c(18.00589, 10.2, 17.2, 11.00589, 17.2, 12)
        p.closeSubpath()
        return p
    }

    private static func iconMotion1() -> Path {
        var p = Path()
        p.m(11, 12)
        p.c(11, 14.76142, 13.23858, 17, 16, 17)
        p.c(18.76142, 17, 21, 14.76142, 21, 12)
        p.c(21, 9.23858, 18.76142, 7, 16, 7)
        p.c(13.23858, 7, 11, 9.23858, 11, 12)
        p.closeSubpath()
        return p
    }

    private static func iconMotion2() -> Path {
        var p = Path()
        p.m(2, 12)
        p.l(8, 12)
        return p
    }

    private static func iconMotion3() -> Path {
        var p = Path()
        p.m(4, 7.5)
        p.l(8.5, 7.5)
        return p
    }

    private static func iconMotion4() -> Path {
        var p = Path()
        p.m(4, 16.5)
        p.l(8.5, 16.5)
        return p
    }

    private static func iconMusic1() -> Path {
        var p = Path()
        p.m(9, 17.5)
        p.l(9, 6.5)
        p.l(19, 4)
        p.l(19, 15.5)
        return p
    }

    private static func iconMusic2() -> Path {
        var p = Path()
        p.m(9, 10)
        p.l(19, 7.5)
        return p
    }

    private static func iconMusic3() -> Path {
        var p = Path()
        p.m(4, 17.5)
        p.c(4, 18.88071, 5.11929, 20, 6.5, 20)
        p.c(7.88071, 20, 9, 18.88071, 9, 17.5)
        p.c(9, 16.11929, 7.88071, 15, 6.5, 15)
        p.c(5.11929, 15, 4, 16.11929, 4, 17.5)
        p.closeSubpath()
        return p
    }

    private static func iconMusic4() -> Path {
        var p = Path()
        p.m(14, 15.5)
        p.c(14, 16.88071, 15.11929, 18, 16.5, 18)
        p.c(17.88071, 18, 19, 16.88071, 19, 15.5)
        p.c(19, 14.11929, 17.88071, 13, 16.5, 13)
        p.c(15.11929, 13, 14, 14.11929, 14, 15.5)
        p.closeSubpath()
        return p
    }

    private static func iconPause1() -> Path {
        var p = Path()
        p.m(7.2, 4.5)
        p.l(9, 4.5)
        p.c(9.66274, 4.5, 10.2, 5.03726, 10.2, 5.7)
        p.l(10.2, 18.3)
        p.c(10.2, 18.96274, 9.66274, 19.5, 9, 19.5)
        p.l(7.2, 19.5)
        p.c(6.53726, 19.5, 6, 18.96274, 6, 18.3)
        p.l(6, 5.7)
        p.c(6, 5.03726, 6.53726, 4.5, 7.2, 4.5)
        p.closeSubpath()
        return p
    }

    private static func iconPause2() -> Path {
        var p = Path()
        p.m(15, 4.5)
        p.l(16.8, 4.5)
        p.c(17.46274, 4.5, 18, 5.03726, 18, 5.7)
        p.l(18, 18.3)
        p.c(18, 18.96274, 17.46274, 19.5, 16.8, 19.5)
        p.l(15, 19.5)
        p.c(14.33726, 19.5, 13.8, 18.96274, 13.8, 18.3)
        p.l(13.8, 5.7)
        p.c(13.8, 5.03726, 14.33726, 4.5, 15, 4.5)
        p.closeSubpath()
        return p
    }

    private static func iconPencil1() -> Path {
        var p = Path()
        p.m(4, 20)
        p.l(8, 20)
        p.l(19, 9)
        p.l(15, 5)
        p.l(4, 16)
        p.closeSubpath()
        return p
    }

    private static func iconPencil2() -> Path {
        var p = Path()
        p.m(13.5, 6.5)
        p.l(17.5, 10.5)
        return p
    }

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

    private static func iconPhone1() -> Path {
        var p = Path()
        p.m(9, 2.5)
        p.l(15, 2.5)
        p.c(16.38071, 2.5, 17.5, 3.61929, 17.5, 5)
        p.l(17.5, 19)
        p.c(17.5, 20.38071, 16.38071, 21.5, 15, 21.5)
        p.l(9, 21.5)
        p.c(7.61929, 21.5, 6.5, 20.38071, 6.5, 19)
        p.l(6.5, 5)
        p.c(6.5, 3.61929, 7.61929, 2.5, 9, 2.5)
        p.closeSubpath()
        return p
    }

    private static func iconPhone2() -> Path {
        var p = Path()
        p.m(11, 18.2)
        p.l(13, 18.2)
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

    private static func iconPlus1() -> Path {
        var p = Path()
        p.m(12, 5)
        p.l(12, 19)
        p.m(5, 12)
        p.l(19, 12)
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

    private static func iconRemoteDesktop1() -> Path {
        var p = Path()
        p.m(11, 17)
        p.l(4.5, 17)
        p.c(3.39543, 17, 2.5, 16.10457, 2.5, 15)
        p.l(2.5, 6)
        p.c(2.5, 4.89543, 3.39543, 4, 4.5, 4)
        p.l(19.5, 4)
        p.c(20.60457, 4, 21.5, 4.89543, 21.5, 6)
        p.l(21.5, 10.5)
        return p
    }

    private static func iconRemoteDesktop2() -> Path {
        var p = Path()
        p.m(8, 21)
        p.l(11, 21)
        p.m(9.5, 17)
        p.l(9.5, 21)
        return p
    }

    private static func iconRemoteDesktop3() -> Path {
        var p = Path()
        p.m(14, 12.5)
        p.l(21.5, 15.5)
        p.l(18.4, 16.7)
        p.l(17.2, 19.8)
        p.closeSubpath()
        return p
    }

    private static func iconRemovePerson1() -> Path {
        var p = Path()
        p.m(5.5, 8)
        p.c(5.5, 9.933, 7.067, 11.5, 9, 11.5)
        p.c(10.933, 11.5, 12.5, 9.933, 12.5, 8)
        p.c(12.5, 6.067, 10.933, 4.5, 9, 4.5)
        p.c(7.067, 4.5, 5.5, 6.067, 5.5, 8)
        p.closeSubpath()
        return p
    }

    private static func iconRemovePerson2() -> Path {
        var p = Path()
        p.m(2.5, 20)
        p.c(2.5, 16.41015, 5.41015, 13.5, 9, 13.5)
        p.c(12.58985, 13.5, 15.5, 16.41015, 15.5, 20)
        p.m(16, 11)
        p.l(22, 11)
        return p
    }

    private static func iconRepeat1() -> Path {
        var p = Path()
        p.m(4, 11.5)
        p.l(4, 10)
        p.c(4, 8.34315, 5.34315, 7, 7, 7)
        p.l(19, 7)
        return p
    }

    private static func iconRepeat2() -> Path {
        var p = Path()
        p.m(16.5, 4.5)
        p.l(19, 7)
        p.l(16.5, 9.5)
        return p
    }

    private static func iconRepeat3() -> Path {
        var p = Path()
        p.m(20, 12.5)
        p.l(20, 14)
        p.c(20, 15.65685, 18.65685, 17, 17, 17)
        p.l(5, 17)
        return p
    }

    private static func iconRepeat4() -> Path {
        var p = Path()
        p.m(7.5, 19.5)
        p.l(5, 17)
        p.l(7.5, 14.5)
        return p
    }

    private static func iconRepeatOne1() -> Path {
        var p = Path()
        p.m(4, 11.5)
        p.l(4, 10)
        p.c(4, 8.34315, 5.34315, 7, 7, 7)
        p.l(19, 7)
        return p
    }

    private static func iconRepeatOne2() -> Path {
        var p = Path()
        p.m(16.5, 4.5)
        p.l(19, 7)
        p.l(16.5, 9.5)
        return p
    }

    private static func iconRepeatOne3() -> Path {
        var p = Path()
        p.m(20, 12.5)
        p.l(20, 14)
        p.c(20, 15.65685, 18.65685, 17, 17, 17)
        p.l(5, 17)
        return p
    }

    private static func iconRepeatOne4() -> Path {
        var p = Path()
        p.m(7.5, 19.5)
        p.l(5, 17)
        p.l(7.5, 14.5)
        return p
    }

    private static func iconRepeatOne5() -> Path {
        var p = Path()
        p.m(11.2, 10.6)
        p.l(12.6, 9.8)
        p.l(12.6, 14.4)
        return p
    }

    private static func iconReply1() -> Path {
        var p = Path()
        p.m(9, 15)
        p.l(4, 10)
        p.l(9, 5)
        return p
    }

    private static func iconReply2() -> Path {
        var p = Path()
        p.m(4, 10)
        p.l(14, 10)
        p.c(17.31371, 10, 20, 12.68629, 20, 16)
        p.l(20, 19)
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

    private static func iconSend1() -> Path {
        var p = Path()
        p.m(4, 12)
        p.l(20, 4)
        p.l(14, 20)
        p.l(11, 13)
        p.closeSubpath()
        return p
    }

    private static func iconSend2() -> Path {
        var p = Path()
        p.m(11, 13)
        p.l(20, 4)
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

    private static func iconShuffle1() -> Path {
        var p = Path()
        p.m(3, 7)
        p.l(6.2, 7)
        p.c(8.3, 7, 9.6, 8, 10.8, 9.9)
        p.l(13.2, 14.1)
        p.c(14.4, 16, 15.7, 17, 17.8, 17)
        p.l(20, 17)
        return p
    }

    private static func iconShuffle2() -> Path {
        var p = Path()
        p.m(3, 17)
        p.l(6.2, 17)
        p.c(7.8, 17, 8.9, 16.4, 9.8, 15.3)
        return p
    }

    private static func iconShuffle3() -> Path {
        var p = Path()
        p.m(14.2, 8.7)
        p.c(15.1, 7.6, 16.2, 7, 17.8, 7)
        p.l(20, 7)
        return p
    }

    private static func iconShuffle4() -> Path {
        var p = Path()
        p.m(17.5, 4.5)
        p.l(20, 7)
        p.l(17.5, 9.5)
        return p
    }

    private static func iconShuffle5() -> Path {
        var p = Path()
        p.m(17.5, 14.5)
        p.l(20, 17)
        p.l(17.5, 19.5)
        return p
    }

    private static func iconSkip1() -> Path {
        var p = Path()
        p.m(5, 5.5)
        p.l(5, 18.5)
        p.l(14.5, 12)
        p.closeSubpath()
        return p
    }

    private static func iconSkip2() -> Path {
        var p = Path()
        p.m(17, 5.5)
        p.l(18.2, 5.5)
        p.c(18.75228, 5.5, 19.2, 5.94772, 19.2, 6.5)
        p.l(19.2, 17.5)
        p.c(19.2, 18.05228, 18.75228, 18.5, 18.2, 18.5)
        p.l(17, 18.5)
        p.c(16.44772, 18.5, 16, 18.05228, 16, 17.5)
        p.l(16, 6.5)
        p.c(16, 5.94772, 16.44772, 5.5, 17, 5.5)
        p.closeSubpath()
        return p
    }

    private static func iconSkipBack1() -> Path {
        var p = Path()
        p.m(19, 5.5)
        p.l(19, 18.5)
        p.l(9.5, 12)
        p.closeSubpath()
        return p
    }

    private static func iconSkipBack2() -> Path {
        var p = Path()
        p.m(5.8, 5.5)
        p.l(7, 5.5)
        p.c(7.55228, 5.5, 8, 5.94772, 8, 6.5)
        p.l(8, 17.5)
        p.c(8, 18.05228, 7.55228, 18.5, 7, 18.5)
        p.l(5.8, 18.5)
        p.c(5.24772, 18.5, 4.8, 18.05228, 4.8, 17.5)
        p.l(4.8, 6.5)
        p.c(4.8, 5.94772, 5.24772, 5.5, 5.8, 5.5)
        p.closeSubpath()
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

    private static func iconSparkle1() -> Path {
        var p = Path()
        p.m(10, 3.5)
        p.l(11.5, 7.8)
        p.c(11.70205, 8.35829, 12.14171, 8.79795, 12.7, 9)
        p.l(17, 10.5)
        p.l(12.7, 12)
        p.c(12.14171, 12.20205, 11.70205, 12.64171, 11.5, 13.2)
        p.l(10, 17.5)
        p.l(8.5, 13.2)
        p.c(8.29795, 12.64171, 7.85829, 12.20205, 7.3, 12)
        p.l(3, 10.5)
        p.l(7.3, 9)
        p.c(7.85829, 8.79795, 8.29795, 8.35829, 8.5, 7.8)
        p.closeSubpath()
        return p
    }

    private static func iconSparkle2() -> Path {
        var p = Path()
        p.m(18.5, 15)
        p.l(18.5, 21)
        return p
    }

    private static func iconSparkle3() -> Path {
        var p = Path()
        p.m(15.5, 18)
        p.l(21.5, 18)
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

    private static func iconSpeakerOff1() -> Path {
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

    private static func iconSpeakerOff2() -> Path {
        var p = Path()
        p.m(17, 9)
        p.l(21, 15)
        p.m(21, 9)
        p.l(17, 15)
        return p
    }

    private static func iconStats1() -> Path {
        var p = Path()
        p.m(4, 20)
        p.l(20, 20)
        p.m(7, 16)
        p.l(7, 11)
        p.m(12, 16)
        p.l(12, 6)
        p.m(17, 16)
        p.l(17, 8)
        return p
    }

    private static func iconTablet1() -> Path {
        var p = Path()
        p.m(6.5, 2.5)
        p.l(17.5, 2.5)
        p.c(18.88071, 2.5, 20, 3.61929, 20, 5)
        p.l(20, 19)
        p.c(20, 20.38071, 18.88071, 21.5, 17.5, 21.5)
        p.l(6.5, 21.5)
        p.c(5.11929, 21.5, 4, 20.38071, 4, 19)
        p.l(4, 5)
        p.c(4, 3.61929, 5.11929, 2.5, 6.5, 2.5)
        p.closeSubpath()
        return p
    }

    private static func iconTablet2() -> Path {
        var p = Path()
        p.m(10.5, 18.2)
        p.l(13.5, 18.2)
        return p
    }

    private static func iconTrash1() -> Path {
        var p = Path()
        p.m(4, 7)
        p.l(20, 7)
        p.m(10, 11)
        p.l(10, 17)
        p.m(14, 11)
        p.l(14, 17)
        p.m(6, 7)
        p.l(7, 19)
        p.c(7, 20.10457, 7.89543, 21, 9, 21)
        p.l(15, 21)
        p.c(16.10457, 21, 17, 20.10457, 17, 19)
        p.l(18, 7)
        p.m(9, 7)
        p.l(9, 4)
        p.l(15, 4)
        p.l(15, 7)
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

    private static func iconUpload1() -> Path {
        var p = Path()
        p.m(12, 15)
        p.l(12, 4)
        p.m(7, 9)
        p.l(12, 4)
        p.l(17, 9)
        p.m(5, 20)
        p.l(19, 20)
        return p
    }

    private static func iconWifi1() -> Path {
        var p = Path()
        p.m(2, 8.5)
        p.c(7.69401, 3.40712, 16.30599, 3.40712, 22, 8.5)
        return p
    }

    private static func iconWifi2() -> Path {
        var p = Path()
        p.m(5, 12)
        p.c(8.98581, 8.43498, 15.01419, 8.43498, 19, 12)
        return p
    }

    private static func iconWifi3() -> Path {
        var p = Path()
        p.m(8.5, 15.5)
        p.c(10.5322, 13.82352, 13.4678, 13.82352, 15.5, 15.5)
        return p
    }

    private static func iconWifi4() -> Path {
        var p = Path()
        p.m(11, 19)
        p.c(11, 19.55228, 11.44772, 20, 12, 20)
        p.c(12.55228, 20, 13, 19.55228, 13, 19)
        p.c(13, 18.44772, 12.55228, 18, 12, 18)
        p.c(11.44772, 18, 11, 18.44772, 11, 19)
        p.closeSubpath()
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
