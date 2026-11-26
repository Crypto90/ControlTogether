import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Shapes

// Every question, note and help over the window, in one look (build/mockups/dialogs):
// a badge for its kind, a small line saying where it comes from, the title, a body that
// scrolls when the window is small, and answers named by what they do, with the
// controller's buttons. The card is as high as head, body and foot measure together,
// so it always holds everything; the head and the answers never scroll away.
//
// Keys: Return or Cross gives the answer the focus ring is on (the primary at first),
// Escape or Circle cancels (cancelWith), Triangle the tertiary answer, ←/→/Tab move the
// ring, ↑/↓ scroll the body. Text never takes the keys.
QQC.Dialog {
    id: modal

    /** "question", "info", "warning", "danger", "done", "neutral" or "app" (the app's own icon). */
    property string kind: "question"
    /** The small line above the title: where the box comes from ("Your consoles", "Update"). */
    property string kicker: ""
    /** The badge's line icon (qrc:/icons/ui/<name>.svg); empty: the kind's own. */
    property string iconName: ""
    /** "small" (420), "medium" (500) or "wide" (600); never wider than the window less 32 a side. */
    property string size: "medium"
    /** The body as plain text, paragraphs apart by a blank line; pieces may follow (the default property). */
    property string text: ""
    property string primaryText: ""
    property string secondaryText: ""
    /** A quiet answer on the left (Triangle): "Remind me later". */
    property string tertiaryText: ""
    /** The primary answer can't be undone: red. */
    property bool danger: kind === "danger"
    /** The × in the corner. */
    property bool closeButton: true
    /** What Escape and Circle do: "secondary" (its answer) or "close" (nothing). */
    property string cancelWith: secondaryText.length > 0 ? "secondary" : "close"
    /** What the × does; as Escape unless the secondary answer does more than cancel (skip, never ask). */
    property string closeWith: cancelWith
    /** The primary answer closes the box; false: it stays (Copy the command, then Done). */
    property bool primaryCloses: true
    /** The primary answer can be given now (false while something it started is busy). */
    property bool primaryEnabled: true
    /** The body beside the badge, under the title; false: across the card (steps, commands, logs). */
    property bool bodyBesideBadge: true
    /** The keys answer (Return, Escape, the arrows); false: the box swallows them, for one that waits
        for any button of the controller (Circle and Cross are answers there, not keys). */
    property bool takesKeys: true
    /** The controller's buttons in front of the answers; false where pressing them means something else. */
    property bool glyphs: true
    /** Where the focus goes back to when the box closes; taken when it opens if not given. */
    property Item restoreFocusItem: null
    /** The body's own pieces (ModalText, ModalChecks, CommandBox, …), under the text. */
    default property alias body: pieces.data

    signal primaryChosen()
    signal secondaryChosen()
    signal tertiaryChosen()
    /** Closed with the × or Escape where that answers nothing. */
    signal dismissed()

    readonly property int cardWidth: Math.max(260, Math.min(size === "small" ? 420 : size === "wide" ? 600 : 500,
                                                            (parent ? parent.width : 600) - 32))
    readonly property int bodyWidth: cardWidth - 48 - (bodyBesideBadge ? 60 : 0)
    /** The answers left to right, as the foot shows them. */
    readonly property var answers: {
        const list = [];
        if (tertiaryText.length > 0)
            list.push("tertiary");
        if (secondaryText.length > 0)
            list.push("secondary");
        if (primaryText.length > 0)
            list.push("primary");
        return list;
    }
    property int ring: -1
    /** The ring shows once the arrows, Tab or the controller move it; before, Return still gives the primary. */
    property bool ringShown: false

    function glyph(name) {
        if (!glyphs)
            return "";
        return typeof root !== "undefined" && root && root.controllerButton ? root.controllerButton(name) : "";
    }

    function choose(which) {
        if (which === "primary") {
            if (!primaryCloses) {
                primaryChosen();
                return;
            }
            restoreFocus();
            primaryChosen();
            modal.accept();
        } else if (which === "secondary") {
            restoreFocus();
            secondaryChosen();
            modal.reject();
        } else if (which === "tertiary") {
            restoreFocus();
            tertiaryChosen();
            modal.close();
        } else {
            restoreFocus();
            dismissed();
            modal.close();
        }
    }

    property bool _restored: false
    function restoreFocus() {
        if (_restored)
            return;
        _restored = true;
        if (restoreFocusItem && restoreFocusItem.visible)
            restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
    }

    parent: QQC.Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: cardWidth
    height: frame.measuredHeight
    modal: true
    focus: true
    // Only the answers, the × and Escape close it: a click beside it might skip an update
    closePolicy: QQC.Popup.NoAutoClose
    padding: 0
    topPadding: 0
    bottomPadding: 0
    header: null
    footer: null

    onAboutToShow: {
        _restored = false;
        ringShown = false;
        ring = answers.indexOf("primary");
        flick.contentY = 0;
        if (!restoreFocusItem) {
            try {
                const w = parent ? parent.Window.window : null;
                if (w)
                    restoreFocusItem = w.activeFocusItem;
            } catch (e) {
                // no window to ask: the focus stays where the closing leaves it
            }
        }
    }
    onOpened: keys.forceActiveFocus(Qt.TabFocusReason)
    // The answers change while it is open (a task ends: Cancel becomes Done): the ring goes back to the primary
    onAnswersChanged: {
        ring = answers.indexOf("primary");
        ringShown = false;
    }
    onClosed: {
        restoreFocus();
        restoreFocusItem = null;
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 180; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 180; easing.type: Easing.OutCubic }
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 120; easing.type: Easing.InCubic }
    }

    QQC.Overlay.modal: Rectangle {
        color: Qt.rgba(5 / 255, 5 / 255, 20 / 255, 0.66)
    }

    background: Item {
        Rectangle {
            id: card
            anchors.fill: parent
            radius: 22
            gradient: Gradient {
                GradientStop { position: 0; color: "#231d45" }
                GradientStop { position: 0.42; color: "#1b1735" }
                GradientStop { position: 1; color: "#17132f" }
            }
        }

        // The kind's light from behind the badge, inside the rounded corner
        Shape {
            x: 7
            y: 7
            width: Math.min(parent.width - 14, 320)
            height: Math.min(parent.height - 14, 230)

            ShapePath {
                strokeWidth: 0
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: 40
                    centerY: 20
                    focalX: 40
                    focalY: 20
                    centerRadius: 170
                    GradientStop { position: 0.0; color: modal.glowColour }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0) }
                }
                startX: 0
                startY: 0
                PathLine { x: Math.min(card.width - 14, 320); y: 0 }
                PathLine { x: Math.min(card.width - 14, 320); y: Math.min(card.height - 14, 230) }
                PathLine { x: 0; y: Math.min(card.height - 14, 230) }
                PathLine { x: 0; y: 0 }
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: 22
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.11)
        }
    }

    /** The light behind the badge and the small line's colour: the kind's, or a look's own. */
    property color glowColour: kind === "danger" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.26)
        : kind === "info" ? Qt.rgba(124 / 255, 134 / 255, 1, 0.24)
        : kind === "warning" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.20)
        : kind === "done" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.20)
        : Qt.rgba(140 / 255, 82 / 255, 1, 0.28)
    property color kickerColour: kind === "danger" ? "#ff8fa8" : kind === "warning" ? Theme.wait : kind === "done" ? Theme.good : Theme.headingSoft

    contentItem: FocusScope {
        id: frame
        /** Head, body and foot as they measure: the card's height. */
        readonly property real maxHeight: (modal.parent ? modal.parent.height : 800) - 48
        readonly property real fixedHeight: 24 + head.height + (foot.visible ? 22 + foot.height : 0) + 20
        readonly property real bodyNeeded: bodyContent.implicitHeight
        readonly property real bodyHeight: bodyNeeded <= 0 ? 0 : Math.max(Math.min(bodyNeeded, maxHeight - fixedHeight - 14), Math.min(bodyNeeded, 72))
        readonly property real measuredHeight: fixedHeight + (bodyHeight > 0 ? 14 + bodyHeight : 0)

        Item {
            id: keys
            focus: true
            Keys.onPressed: (event) => {
                const k = event.key;
                if (!modal.takesKeys) {
                    event.accepted = true;
                    return;
                }
                if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) {
                    // Without a primary (a task at work) Return gives nothing until the ring is moved
                    if (modal.ring >= 0 && modal.ring < modal.answers.length) {
                        if (modal.answers[modal.ring] !== "primary" || modal.primaryEnabled)
                            modal.choose(modal.answers[modal.ring]);
                    }
                    else if (modal.answers.length === 0)
                        modal.choose("close");
                } else if (k === Qt.Key_Escape || k === Qt.Key_Back) {
                    modal.choose(modal.cancelWith === "secondary" && modal.secondaryText.length > 0 ? "secondary" : "close");
                } else if (k === Qt.Key_Yes) {
                    if (modal.tertiaryText.length > 0)
                        modal.choose("tertiary");
                } else if (k === Qt.Key_Left || k === Qt.Key_Backtab) {
                    if (modal.ring < 0)
                        modal.ring = modal.answers.length - 1;
                    else if (modal.ringShown)
                        modal.ring = Math.max(0, modal.ring - 1);
                    modal.ringShown = true;
                } else if (k === Qt.Key_Right || k === Qt.Key_Tab) {
                    if (modal.ring < 0)
                        modal.ring = modal.answers.length - 1;
                    else if (modal.ringShown)
                        modal.ring = Math.min(modal.answers.length - 1, modal.ring + 1);
                    modal.ringShown = true;
                } else if (k === Qt.Key_Up) {
                    flick.contentY = Math.max(0, flick.contentY - 60);
                } else if (k === Qt.Key_Down) {
                    flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY + 60));
                } else {
                    return;
                }
                event.accepted = true;
            }
        }

        // ---- head: badge, small line and title, the ×
        Item {
            id: head
            x: 24
            y: 24
            width: modal.cardWidth - 48
            height: Math.max(46, titles.height)

            Rectangle {
                id: badge
                width: 46
                height: 46
                radius: 15
                visible: modal.kind !== "app"
                color: modal.kind === "info" ? Qt.rgba(124 / 255, 134 / 255, 1, 0.16)
                     : modal.kind === "danger" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.15)
                     : modal.kind === "warning" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.14)
                     : modal.kind === "done" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.14)
                     : modal.kind === "neutral" ? Qt.rgba(1, 1, 1, 0.07) : "transparent"
                border.width: modal.kind === "question" ? 0 : 1
                border.color: modal.kind === "info" ? Qt.rgba(124 / 255, 134 / 255, 1, 0.35)
                            : modal.kind === "danger" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.4)
                            : modal.kind === "warning" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.38)
                            : modal.kind === "done" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.38)
                            : Qt.rgba(1, 1, 1, 0.12)
                gradient: modal.kind === "question" ? brandGradient : null

                Gradient {
                    id: brandGradient
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Theme.brandFrom }
                    GradientStop { position: 1; color: Theme.brandTo }
                }

                Icon {
                    anchors.centerIn: parent
                    size: 22
                    iconName: modal.iconName.length > 0 ? modal.iconName
                        : modal.kind === "info" ? "info" : modal.kind === "warning" ? "alert"
                        : modal.kind === "danger" ? "trash" : modal.kind === "done" ? "check" : "help"
                    color: modal.kind === "info" ? Theme.headingSoft : modal.kind === "danger" ? "#ff7a98"
                         : modal.kind === "warning" ? Theme.wait : modal.kind === "done" ? Theme.good
                         : modal.kind === "neutral" ? "#e6e2ff" : "#ffffff"
                }
            }

            Image {
                visible: modal.kind === "app"
                width: 46
                height: 46
                sourceSize: Qt.size(92, 92)
                source: Theme.iconBase + "app-icon.svg"
            }

            Column {
                id: titles
                x: 60
                width: parent.width - 60 - (modal.closeButton ? 40 : 0)
                spacing: 3
                topPadding: 1

                Text {
                    width: parent.width
                    visible: modal.kicker.length > 0
                    text: modal.kicker.toUpperCase()
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    font.weight: Font.ExtraBold
                    font.letterSpacing: 1.4
                    color: modal.kickerColour
                }

                Text {
                    width: parent.width
                    text: modal.title
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    lineHeight: 1.12
                    font.pixelSize: 19
                    font.weight: Font.ExtraBold
                    color: Theme.text
                }
            }

            QQC.AbstractButton {
                id: closeX
                visible: modal.closeButton
                anchors.right: parent.right
                anchors.rightMargin: -6
                y: -4
                width: 32
                height: 32
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Close")
                onClicked: modal.choose(modal.closeWith === "secondary" && modal.secondaryText.length > 0 ? "secondary" : "close")

                background: Rectangle {
                    radius: 16
                    color: closeX.down ? Qt.rgba(1, 1, 1, 0.16) : closeX.hovered ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(1, 1, 1, 0.06)
                }
                contentItem: Item {
                    Icon {
                        anchors.centerIn: parent
                        size: 14
                        iconName: "close"
                        color: Theme.textSoft
                    }
                }
            }
        }

        // ---- body: the text, then the pieces; scrolls when the window is small
        Flickable {
            id: flick
            x: 24 + (modal.bodyBesideBadge ? 60 : 0)
            y: head.y + head.height + 14
            width: modal.bodyWidth
            height: frame.bodyHeight
            visible: frame.bodyHeight > 0
            clip: true
            contentWidth: width
            contentHeight: bodyContent.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height + 1

            Column {
                id: bodyContent
                width: flick.width
                spacing: 10

                Repeater {
                    model: modal.text.length > 0 ? modal.text.split(/\n\s*\n/) : []

                    Text {
                        required property string modelData
                        width: bodyContent.width
                        text: modelData
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        lineHeight: 1.3
                        font.pixelSize: 15
                        color: Theme.textSoft
                    }
                }

                Column {
                    id: pieces
                    width: bodyContent.width
                    spacing: 10
                    visible: children.length > 0
                }
            }
        }

        // When the body scrolls: a fade at its foot while there is more, and a thin rail
        Rectangle {
            visible: flick.interactive && flick.contentY < flick.contentHeight - flick.height - 2
            x: flick.x
            y: flick.y + flick.height - 28
            width: flick.width
            height: 28
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(23 / 255, 19 / 255, 47 / 255, 0) }
                GradientStop { position: 1; color: "#17132f" }
            }
        }

        Rectangle {
            visible: flick.interactive
            x: modal.cardWidth - 12
            y: flick.y
            width: 4
            height: flick.height
            radius: 2
            color: Qt.rgba(1, 1, 1, 0.06)

            Rectangle {
                width: 4
                radius: 2
                color: Qt.rgba(1, 1, 1, 0.28)
                height: Math.max(24, parent.height * flick.height / Math.max(1, flick.contentHeight))
                y: (parent.height - height) * (flick.contentY / Math.max(1, flick.contentHeight - flick.height))
            }
        }

        // ---- foot: a quiet answer on the left, the others on the right
        Item {
            id: foot
            visible: modal.answers.length > 0
            x: 24
            y: (flick.visible ? flick.y + flick.height : head.y + head.height) + 22
            width: modal.cardWidth - 48
            height: Math.max(tertiary.visible ? tertiary.implicitHeight : 0, secondary.visible ? secondary.implicitHeight : 0,
                             primary.visible ? primary.implicitHeight : 0)

            ModalButton {
                id: tertiary
                visible: modal.tertiaryText.length > 0
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                kind: "text"
                text: modal.tertiaryText
                glyph: modal.glyph("pyramid")
                ringed: modal.ringShown && modal.answers[modal.ring] === "tertiary"
                onClicked: modal.choose("tertiary")
            }

            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                ModalButton {
                    id: secondary
                    visible: modal.secondaryText.length > 0
                    kind: "secondary"
                    text: modal.secondaryText
                    glyph: modal.glyph("moon")
                    ringed: modal.ringShown && modal.answers[modal.ring] === "secondary"
                    onClicked: modal.choose("secondary")
                }

                ModalButton {
                    id: primary
                    visible: modal.primaryText.length > 0
                    kind: modal.danger ? "danger" : "primary"
                    enabled: modal.primaryEnabled
                    opacity: enabled ? 1 : 0.55
                    text: modal.primaryText
                    glyph: modal.glyph("cross")
                    ringed: modal.ringShown && modal.answers[modal.ring] === "primary"
                    onClicked: modal.choose("primary")
                }
            }
        }
    }
}
