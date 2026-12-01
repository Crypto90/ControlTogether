import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T

// The app's tooltip, for every ToolTip in it (the ToolTip.text and ToolTip.visible that buttons and
// rows set): a small card in the look of its boxes (controls/Toast.qml) instead of Material's grey
// strip. The app's Qt Quick Controls style, ControlTogetherStyle (qtquickcontrols2.conf, qmldir), is
// Material with this one control replaced, so each place keeps what it says and when; only the look
// changes. Its colours are controls/Theme.qml's: a style cannot import the app's own controls.
T.ToolTip {
    id: control

    /** Longer words break into lines at this width instead of running across the window. */
    readonly property int maxTextWidth: 320

    // Above what it explains, centred; the popup turns it below where the window has no room above
    x: parent ? Math.round((parent.width - implicitWidth) / 2) : 0
    y: -implicitHeight - 8

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    margins: 10
    topPadding: 7
    bottomPadding: 8
    leftPadding: 12
    rightPadding: 12

    font.pixelSize: 13
    font.weight: Font.Medium
    font.letterSpacing: 0.1

    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent | T.Popup.CloseOnReleaseOutsideParent

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 140; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.94; to: 1.0; duration: 200; easing.type: Easing.OutBack; easing.overshoot: 1.4 }
        }
    }

    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 90; easing.type: Easing.InCubic }
    }

    contentItem: Item {
        // As wide as the words need, up to maxTextWidth; longer ones wrap onto more lines
        implicitWidth: Math.min(control.maxTextWidth, Math.ceil(measure.implicitWidth))
        implicitHeight: label.implicitHeight

        Text {
            id: label
            width: parent.width
            text: control.text
            font: control.font
            color: "#f3f1ff" // Theme.text
            wrapMode: Text.Wrap
            lineHeight: 1.12
            horizontalAlignment: lineCount > 1 ? Text.AlignLeft : Text.AlignHCenter
        }
    }

    background: Item {
        implicitHeight: 30

        // The words on one line, for the card's width
        Text {
            id: measure
            visible: false
            text: control.text
            font: control.font
        }

        Rectangle {
            id: card
            anchors.fill: parent
            radius: 10
            gradient: Gradient {
                GradientStop { position: 0; color: "#262049" }
                GradientStop { position: 1; color: "#18142f" }
            }
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.12) // Theme.lineStrong, a little lighter
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: Qt.rgba(0, 0, 0, 0.5)
                shadowBlur: 0.6
                shadowVerticalOffset: 4
            }

            // A thin light of the brand's colours along the top edge (Theme.brandFrom to brandTo)
            Rectangle {
                anchors.top: parent.top
                anchors.topMargin: 1
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - 2 * parent.radius
                height: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0.549, 0.322, 1.0, 0.0) }
                    GradientStop { position: 0.3; color: Qt.rgba(0.549, 0.322, 1.0, 0.85) }
                    GradientStop { position: 0.7; color: Qt.rgba(0.941, 0.275, 0.608, 0.85) }
                    GradientStop { position: 1.0; color: Qt.rgba(0.941, 0.275, 0.608, 0.0) }
                }
            }
        }
    }
}
