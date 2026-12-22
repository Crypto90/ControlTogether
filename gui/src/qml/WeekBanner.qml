import QtQuick
import QtQuick.Shapes
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C
import "controls/padshapes.js" as Shapes

// "New this week" in the start page's head (MainView.qml): this week's look as itself, a small banner
// of its own picture (the motif's side of it, darkened where the words stand), its name in its colour,
// and its controller skin standing at the banner's edge like a sticker, playing while the pointer is
// on it. Opens the look's window, as on its Friday (Main.qml showWeeklyLook). While that window was
// not seen here, a light at its corner calls in two calm steps.
QQC.AbstractButton {
    id: banner

    /** This week's look as LiveScenes::storeLooks gives it (id, name, accent, previewUrl, noticed). */
    property var look: null
    /** A narrow window: the name alone. */
    property bool compact: false
    property bool firstInFocusChain: true
    property bool lastInFocusChain: true

    readonly property color accent: look && look.accent ? look.accent : C.Theme.focus
    /** The look's own controller skin (the skins' list: family "look"), drawn when its file is here. */
    readonly property var skin: look ? (Chiaki.skins ? Chiaki.skins.skins : []).find((s) => s.family === "look" && s.look === look.id) || null : null
    readonly property bool hasSkin: !!skin && (skin.store || "").length > 0
    readonly property bool calling: !!look && !look.noticed
    readonly property real skinRoom: hasSkin ? 46 : 0

    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    implicitHeight: C.Theme.touch
    implicitWidth: skinRoom + 18 + words.implicitWidth + (compact ? 30 : 84)
    /** How wide it is with all its words and with the name alone, whichever it shows (the head's row asks). */
    readonly property real fullWidth: skinRoom + 18 + Math.max(headWidth.width, nameWidth.width) + 84
    readonly property real shortWidth: skinRoom + 18 + shortNameWidth.width + 30
    Accessible.role: Accessible.Button
    Accessible.name: look ? qsTr("New this week: %1").arg(look.name) : ""
    Accessible.description: qsTr("This week's look and its controller skin")
    QQC.ToolTip.visible: hovered
    QQC.ToolTip.delay: 600
    QQC.ToolTip.text: qsTr("This week's look and its controller skin")

    Keys.onPressed: (event) => C.FocusChain.handle(banner, event)

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    TextMetrics {
        id: headWidth
        font: headLabel.font
        text: headLabel.text
    }

    TextMetrics {
        id: nameWidth
        font.pixelSize: 15
        font.weight: Font.ExtraBold
        text: banner.look ? banner.look.name : ""
    }

    TextMetrics {
        id: shortNameWidth
        font.pixelSize: 14
        font.weight: Font.ExtraBold
        text: nameWidth.text
    }

    // The look's picture, the motif's side, larger than the banner: drawn into the banner's round shape
    Item {
        id: art
        width: banner.width
        height: banner.height
        visible: false
        clip: true

        Rectangle {
            anchors.fill: parent
            color: Qt.darker(banner.accent, 4.2)
        }

        // The looks' pictures are the right side of their Starting soon (the motif's side): its
        // middle right of the banner, large, the rest of it behind the words
        Image {
            readonly property real h: banner.height * 3.6
            height: h
            width: h * 16 / 9
            x: banner.width * 0.84 - width * 0.86
            y: banner.height * 0.5 - h * 0.46
            source: banner.look ? (banner.look.previewUrl || "") : ""
            fillMode: Image.PreserveAspectCrop
            sourceSize.height: Math.ceil(h * 2)
            asynchronous: true
            smooth: true
            scale: banner.hovered ? 1.06 : 1
            transformOrigin: Item.Right
            Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        }
    }

    ShaderEffectSource {
        id: artTexture
        sourceItem: art
        hideSource: true
        live: true
        visible: false
    }

    background: Item {
        // The light of the look around it while it calls
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: height / 2
            color: "transparent"
            border.width: 2
            border.color: Qt.rgba(banner.accent.r, banner.accent.g, banner.accent.b, banner.calling && light.lit ? 0.55 : 0)
        }

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            // The picture
            ShapePath {
                strokeWidth: 0
                strokeColor: "transparent"
                fillItem: artTexture
                PathRectangle {
                    width: banner.width
                    height: banner.height
                    radius: banner.height / 2
                }
            }

            // Dark where the words stand, the picture clear at the motif
            ShapePath {
                strokeWidth: 1
                strokeColor: Qt.rgba(banner.accent.r, banner.accent.g, banner.accent.b, banner.hovered || banner.visualFocus ? 0.85 : 0.5)
                fillGradient: LinearGradient {
                    x1: 0
                    y1: 0
                    x2: banner.width
                    y2: 0
                    GradientStop { position: 0; color: Qt.rgba(8 / 255, 7 / 255, 18 / 255, 0.9) }
                    GradientStop { position: Math.min(0.7, (banner.skinRoom + 18 + words.implicitWidth) / Math.max(1, banner.width)); color: Qt.rgba(8 / 255, 7 / 255, 18 / 255, 0.5) }
                    GradientStop { position: 1; color: Qt.rgba(8 / 255, 7 / 255, 18 / 255, 0) }
                }
                PathRectangle {
                    x: 0.5
                    y: 0.5
                    width: banner.width - 1
                    height: banner.height - 1
                    radius: (banner.height - 1) / 2
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -4
            radius: height / 2
            color: "transparent"
            border.width: 2
            border.color: C.Theme.focus
            visible: banner.visualFocus
        }
    }

    contentItem: Item {
        Column {
            id: words
            x: banner.skinRoom + 18 - banner.leftPadding
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            Text {
                id: headLabel
                visible: !banner.compact
                textFormat: Text.PlainText
                font.pixelSize: 9
                font.weight: Font.ExtraBold
                font.letterSpacing: 1.4
                color: Qt.tint(banner.accent, Qt.rgba(1, 1, 1, 0.25))
                text: qsTr("NEW THIS WEEK")
            }

            C.GradientText {
                text: banner.look ? banner.look.name : ""
                font.pixelSize: banner.compact ? 14 : 15
                font.weight: Font.ExtraBold
                from: "#ffffff"
                to: Qt.tint(banner.accent, Qt.rgba(1, 1, 1, 0.3))
            }
        }
    }

    // Its controller skin, a sticker at the banner's edge: plays while the pointer is on it
    C.SkinPad {
        id: sticker
        visible: banner.hasSkin
        store: banner.hasSkin ? banner.skin.store : ""
        shape: Chiaki.skins && Chiaki.skins.shape ? Chiaki.skins.shape : "ds"
        factor: 0.072
        x: -8
        y: (banner.height - height) / 2 + 1
        rotation: banner.hovered ? -4 : -14
        Behavior on rotation { NumberAnimation { duration: 260; easing.type: Easing.OutBack } }
        pad: banner.hovered ? stickerPlay.pad : null
    }

    Timer {
        id: stickerPlay
        property var pad: null
        interval: 33
        repeat: true
        running: banner.hovered && banner.hasSkin
        onTriggered: stickerPlay.pad = Shapes.demoPad(Date.now() / 1000)
    }

    // The calling light: two calm steps (any running animation has the whole window drawn at the
    // screen's rate, as the start page's other lights know)
    Rectangle {
        id: light
        property bool lit: true
        visible: banner.calling
        x: banner.width - width - 9
        y: 7
        width: 8
        height: 8
        radius: 4
        color: banner.accent
        opacity: lit ? 1 : 0.35
        border.width: 1
        border.color: Qt.rgba(0, 0, 0, 0.4)

        Timer {
            interval: 900
            repeat: true
            running: banner.calling && banner.visible
            onTriggered: light.lit = !light.lit
            onRunningChanged: if (!running) light.lit = true
        }
    }
}
