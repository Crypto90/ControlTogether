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
    id: box

    /** "question", "info", "warning", "danger", "done", "neutral" or "app" (the app's own icon). */
    property string kind: "question"
    /** The small line above the title: where the box comes from ("Your consoles", "Update"). */
    property string kicker: ""
    /** The badge's line icon (qrc:/icons/ui/<name>.svg); empty: the kind's own. */
    property string iconName: ""
    /** "small" (420), "medium" (500), "wide" (600), "showcase" (780, WeeklyLookNotice.qml) or "pictures" (1060, GameNight.qml) or "editor" (1250, ClipDialog.qml); never wider than the window less 32 a side. */
    property string size: "medium"
    /** The body as plain text, paragraphs apart by a blank line; pieces may follow (the default property). */
    property string text: ""
    property string primaryText: ""
    property string secondaryText: ""
    /** A quiet answer on the left (Triangle): "Remind me later". */
    property string tertiaryText: ""
    /** The controller button shown on the secondary answer; empty where Circle doesn't give it (cancelWith "close"). */
    property string secondaryGlyph: "moon"
    /** The primary answer can't be undone: red. */
    property bool danger: kind === "danger"
    /** The × in the corner. */
    property bool closeButton: true
    /**
     * A picture over the card's whole width at its top (a showcase: WeeklyLookNotice.qml), its height its
     * own; it rounds its own corners with the card's (22), and may go on under the foot down to the card's
     * end (the card's height is the dialog's). The head stays under it unless headShown is false, when
     * the hero says what the card is (its own × as well).
     */
    property Item hero: null
    property bool headShown: true
    onHeroChanged: if (hero) hero.parent = heroBox
    /** A quiet line at the foot's left, beside the answers (where no quiet answer is): a showcase's own words. */
    property string footNote: ""
    /** What Escape and Circle do: "secondary" (its answer) or "close" (nothing). */
    property string cancelWith: secondaryText.length > 0 ? "secondary" : "close"
    /** What the × does; as Escape unless the secondary answer does more than cancel (skip, never ask). */
    property string closeWith: cancelWith
    /** The primary answer closes the box; false: it stays (Copy the command, then Done). */
    property bool primaryCloses: true
    /** The third answer leaves the dialog open (GameNight.qml's Save picture…: the pictures must still be there). */
    property bool tertiaryCloses: true
    /** The secondary answer closes the box; false: it stays (ClipDialog.qml's Stop, while a video is made). */
    property bool secondaryCloses: true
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

    readonly property int cardWidth: Math.max(260, Math.min(size === "small" ? 420 : size === "wide" ? 600 : size === "showcase" ? 780 : size === "pictures" ? 1060 : size === "editor" ? 1250 : 500,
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
    /**
     * Choices in the body that the ring reaches too (SupportNotice's ways to help): `picks` of them in a
     * row above the answers. Up moves the ring into the row, Left and Right along it, Down back to the
     * answers, Return gives picked(index). `pick` is the one ringed, -1 while the ring is on the answers.
     */
    property int picks: 0
    property int pick: -1
    signal picked(int index)

    function glyph(name) {
        if (!glyphs || !name)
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
            box.accept();
        } else if (which === "secondary") {
            if (!secondaryCloses) {
                secondaryChosen();
                return;
            }
            restoreFocus();
            secondaryChosen();
            box.reject();
        } else if (which === "tertiary") {
            if (!tertiaryCloses) {
                tertiaryChosen();
                return;
            }
            restoreFocus();
            tertiaryChosen();
            box.close();
        } else {
            restoreFocus();
            dismissed();
            box.close();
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
        pick = -1;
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

        // The kind's light from behind the badge, up to the card's edge and round with its corner
        // (it fades out long before its right and bottom end, so those can stay straight)
        Shape {
            id: glow
            readonly property real r: 21
            readonly property real w: Math.min(parent.width - 2, 320)
            readonly property real h: Math.min(parent.height - 2, 230)
            x: 1
            y: 1
            width: w
            height: h

            ShapePath {
                strokeWidth: 0
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: 46
                    centerY: 26
                    focalX: 46
                    focalY: 26
                    centerRadius: 176
                    GradientStop { position: 0.0; color: box.glowColour }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0) }
                }
                startX: 0
                startY: glow.r
                PathArc { x: glow.r; y: 0; radiusX: glow.r; radiusY: glow.r }
                PathLine { x: glow.w; y: 0 }
                PathLine { x: glow.w; y: glow.h }
                PathLine { x: 0; y: glow.h }
                PathLine { x: 0; y: glow.r }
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
        readonly property real maxHeight: (box.parent ? box.parent.height : 800) - 48
        readonly property real fixedHeight: heroBox.height + (box.headShown ? 24 + head.height : 6) + (foot.visible ? 22 + foot.height : 0) + 20
        readonly property real bodyNeeded: bodyContent.implicitHeight
        readonly property real bodyHeight: bodyNeeded <= 0 ? 0 : Math.max(Math.min(bodyNeeded, maxHeight - fixedHeight - 14), Math.min(bodyNeeded, 72))
        readonly property real measuredHeight: fixedHeight + (bodyHeight > 0 ? 14 + bodyHeight : 0)

        Item {
            id: keys
            focus: true
            Keys.onPressed: (event) => {
                const k = event.key;
                if (!box.takesKeys) {
                    event.accepted = true;
                    return;
                }
                // The ring in the row of choices (picks): along it, back down to the answers, or one chosen
                if (box.pick >= 0 && box.pick < box.picks) {
                    if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) {
                        box.picked(box.pick);
                        event.accepted = true;
                        return;
                    } else if (k === Qt.Key_Left || k === Qt.Key_Backtab) {
                        box.pick = Math.max(0, box.pick - 1);
                        event.accepted = true;
                        return;
                    } else if (k === Qt.Key_Right || k === Qt.Key_Tab) {
                        box.pick = Math.min(box.picks - 1, box.pick + 1);
                        event.accepted = true;
                        return;
                    } else if (k === Qt.Key_Down) {
                        box.pick = -1;
                        event.accepted = true;
                        return;
                    }
                } else if (k === Qt.Key_Up && box.picks > 0) {
                    box.pick = 0;
                    box.ringShown = true;
                    event.accepted = true;
                    return;
                }
                if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) {
                    // Without a primary (a task at work) Return gives nothing until the ring is moved
                    if (box.ring >= 0 && box.ring < box.answers.length) {
                        if (box.answers[box.ring] !== "primary" || box.primaryEnabled)
                            box.choose(box.answers[box.ring]);
                    }
                    else if (box.answers.length === 0)
                        box.choose("close");
                } else if (k === Qt.Key_Escape || k === Qt.Key_Back) {
                    box.choose(box.cancelWith === "secondary" && box.secondaryText.length > 0 ? "secondary" : "close");
                } else if (k === Qt.Key_Yes) {
                    if (box.tertiaryText.length > 0)
                        box.choose("tertiary");
                } else if (k === Qt.Key_Left || k === Qt.Key_Backtab) {
                    if (box.ring < 0)
                        box.ring = box.answers.length - 1;
                    else if (box.ringShown)
                        box.ring = Math.max(0, box.ring - 1);
                    box.ringShown = true;
                } else if (k === Qt.Key_Right || k === Qt.Key_Tab) {
                    if (box.ring < 0)
                        box.ring = box.answers.length - 1;
                    else if (box.ringShown)
                        box.ring = Math.min(box.answers.length - 1, box.ring + 1);
                    box.ringShown = true;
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

        // ---- the hero: a picture over the card's whole width (it rounds its own top corners)
        Item {
            id: heroBox
            x: 0
            y: 0
            width: box.cardWidth
            height: box.hero ? box.hero.height : 0
            visible: !!box.hero
        }

        // ---- head: badge, small line and title, the ×
        Item {
            id: head
            x: 24
            y: heroBox.height + 24
            width: box.cardWidth - 48
            height: box.headShown ? Math.max(46, titles.height) : 0
            visible: box.headShown

            Rectangle {
                id: badge
                width: 46
                height: 46
                radius: 15
                visible: box.kind !== "app"
                color: box.kind === "info" ? Qt.rgba(124 / 255, 134 / 255, 1, 0.16)
                     : box.kind === "danger" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.15)
                     : box.kind === "warning" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.14)
                     : box.kind === "done" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.14)
                     : box.kind === "neutral" ? Qt.rgba(1, 1, 1, 0.07) : "transparent"
                border.width: box.kind === "question" ? 0 : 1
                border.color: box.kind === "info" ? Qt.rgba(124 / 255, 134 / 255, 1, 0.35)
                            : box.kind === "danger" ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.4)
                            : box.kind === "warning" ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.38)
                            : box.kind === "done" ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.38)
                            : Qt.rgba(1, 1, 1, 0.12)
                gradient: box.kind === "question" ? brandGradient : null

                Gradient {
                    id: brandGradient
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Theme.brandFrom }
                    GradientStop { position: 1; color: Theme.brandTo }
                }

                Icon {
                    anchors.centerIn: parent
                    size: 22
                    iconName: box.iconName.length > 0 ? box.iconName
                        : box.kind === "info" ? "info" : box.kind === "warning" ? "alert"
                        : box.kind === "danger" ? "trash" : box.kind === "done" ? "check" : "help"
                    color: box.kind === "info" ? Theme.headingSoft : box.kind === "danger" ? "#ff7a98"
                         : box.kind === "warning" ? Theme.wait : box.kind === "done" ? Theme.good
                         : box.kind === "neutral" ? "#e6e2ff" : "#ffffff"
                }
            }

            Image {
                visible: box.kind === "app"
                width: 46
                height: 46
                sourceSize: Qt.size(92, 92)
                source: Theme.iconBase + "app-icon.svg"
            }

            Column {
                id: titles
                x: 60
                width: parent.width - 60 - (box.closeButton ? 40 : 0)
                spacing: 3
                topPadding: 1

                Text {
                    width: parent.width
                    visible: box.kicker.length > 0
                    text: box.kicker.toUpperCase()
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    font.weight: Font.ExtraBold
                    font.letterSpacing: 1.4
                    color: box.kickerColour
                }

                Text {
                    width: parent.width
                    text: box.title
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
                visible: box.closeButton
                anchors.right: parent.right
                anchors.rightMargin: -6
                y: -4
                width: 32
                height: 32
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Close")
                onClicked: box.choose(box.closeWith === "secondary" && box.secondaryText.length > 0 ? "secondary" : "close")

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
            x: 24 + (box.bodyBesideBadge ? 60 : 0)
            y: box.headShown ? head.y + head.height + 14 : heroBox.height + 20
            width: box.bodyWidth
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
                    model: box.text.length > 0 ? box.text.split(/\n\s*\n/) : []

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
            x: box.cardWidth - 12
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
            visible: box.answers.length > 0
            x: 24
            y: (flick.visible ? flick.y + flick.height : box.headShown ? head.y + head.height : heroBox.height) + 22
            width: box.cardWidth - 48
            /** The quiet answer and the others don't fit on one line: it goes under them. */
            readonly property bool stacked: tertiary.visible && tertiary.implicitWidth + 16 + answersRow.implicitWidth > width
            readonly property real rowHeight: Math.max(secondary.visible ? secondary.implicitHeight : 0, primary.visible ? primary.implicitHeight : 0)
            height: stacked ? rowHeight + 6 + tertiary.implicitHeight
                            : Math.max(tertiary.visible ? tertiary.implicitHeight : 0, note.visible ? note.implicitHeight : 0, rowHeight)

            Text {
                id: note
                visible: box.footNote.length > 0 && !tertiary.visible
                anchors.left: parent.left
                y: Math.round((foot.height - height) / 2)
                width: Math.max(0, foot.width - answersRow.implicitWidth - 20)
                text: box.footNote
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font.pixelSize: 13
                lineHeight: 1.15
                color: Theme.textSoft
            }

            ModalButton {
                id: tertiary
                visible: box.tertiaryText.length > 0
                anchors.left: parent.left
                y: foot.stacked ? foot.rowHeight + 6 : Math.round((foot.height - height) / 2)
                kind: "text"
                text: box.tertiaryText
                glyph: box.glyph("pyramid")
                ringed: box.ringShown && box.pick < 0 && box.answers[box.ring] === "tertiary"
                onClicked: box.choose("tertiary")
            }

            Row {
                id: answersRow
                anchors.right: parent.right
                y: foot.stacked ? 0 : Math.round((foot.height - height) / 2)
                spacing: 10

                ModalButton {
                    id: secondary
                    visible: box.secondaryText.length > 0
                    kind: "secondary"
                    text: box.secondaryText
                    glyph: box.glyph(box.secondaryGlyph)
                    ringed: box.ringShown && box.pick < 0 && box.answers[box.ring] === "secondary"
                    onClicked: box.choose("secondary")
                }

                ModalButton {
                    id: primary
                    visible: box.primaryText.length > 0
                    kind: box.danger ? "danger" : "primary"
                    enabled: box.primaryEnabled
                    opacity: enabled ? 1 : 0.55
                    text: box.primaryText
                    glyph: box.glyph("cross")
                    ringed: box.ringShown && box.pick < 0 && box.answers[box.ring] === "primary"
                    onClicked: box.choose("primary")
                }
            }
        }
    }
}
