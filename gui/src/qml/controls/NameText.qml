import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "nameplates.mjs" as Plates

// A player's name in their nameplate's colours (docs/controller-skins.md "Nameplates"), as the page
// draws it (web/js/nameplates.js fillName): the name's own text as a mask over its colours, with the
// nameplate's light; a plain name without one. As wide as the name is, up to `maxWidth`, where it is
// cut with "…".
Item {
    id: name

    property string text: ""
    property string plateId: ""
    property real pixelSize: 14
    property int weight: Font.Bold
    property color plainColor: "#f3f1ff"
    property real maxWidth: 400

    /** The looks' own nameplates the looks server lists (LiveSkins.servedPlates), known before drawing (once a change). */
    readonly property var plate: {
        if (Chiaki.skins)
            Plates.addPlatesOf(Chiaki.skins.platesRevision, () => Chiaki.skins.servedPlates || []);
        return Plates.nameplateOf(plateId);
    }

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    Text {
        id: label
        text: name.text
        textFormat: Text.PlainText
        width: Math.min(name.maxWidth, implicitWidth)
        elide: Text.ElideRight
        color: name.plate ? "white" : name.plainColor
        font.pixelSize: name.pixelSize
        font.weight: name.weight
        // With a nameplate only its shape is used, as the mask of the colours below
        visible: !name.plate
        layer.enabled: !!name.plate
    }

    // The nameplate's colours, left to right, cut to the name's letters, with the plate's light round
    // them (the light as its own layer: a shadow in the mask's effect would stretch the mask)
    Item {
        visible: !!name.plate
        x: -pad
        y: -pad
        width: label.width + 2 * pad
        height: label.height + 2 * pad
        readonly property real pad: Math.ceil(name.pixelSize * 0.6)
        layer.enabled: !!name.plate
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: name.plate ? name.plate.glow : "transparent"
            shadowBlur: 0.45
            shadowHorizontalOffset: 0
            shadowVerticalOffset: 0
        }

        Rectangle {
            x: parent.pad
            y: parent.pad
            width: label.width
            height: label.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: name.plate ? name.plate.text[0] : "white" }
                // Two colours: the middle stop sits on the last, as the page's even run from one to the other
                GradientStop {
                    position: name.plate && name.plate.text.length > 2 ? 0.5 : 1.0
                    color: name.plate ? name.plate.text[Math.min(1, name.plate.text.length - 1)] : "white"
                }
                GradientStop { position: 1.0; color: name.plate ? name.plate.text[name.plate.text.length - 1] : "white" }
            }
            layer.enabled: !!name.plate
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: label
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
        }
    }
}
