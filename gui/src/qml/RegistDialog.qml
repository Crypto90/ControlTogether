import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C

// Links the app to a console once, in three steps in the order they are done: the PlayStation
// account, the page on the console, the number it shows (or none, where the account knows the
// console). What the app knows by itself is behind More. What happens then shows in a note over
// the page; opened from the Host page, it goes back there.
DialogView {
    id: dialog
    property bool ps5: true
    property alias host: hostField.text
    /** Which console it is, as the registration knows it: PS5 1000100; PS4 by its
     *  system software 1000 (8.0 or newer), 900 (7.x) or 800 (older than 7.0). */
    property int consoleTarget: ps5 ? 1000100 : ps4Target
    /** The PS4 choice, kept while PS5 is chosen for a moment. */
    property int ps4Target: 1000
    readonly property bool isPs4: consoleTarget !== 1000100
    /** A PS4 older than 7.0 registers with the online ID, all others with the account ID. */
    readonly property bool usesOnlineId: consoleTarget === 800

    title: consoleName ? qsTr("Set up %1").arg(consoleName) : qsTr("Register a console")
    buttonText: qsTr("Register")
    buttonEnabled: hostField.text.trim() && pin.acceptableInput && cpin.acceptableInput && (!usesOnlineId || onlineId.text.trim()) && (usesOnlineId || accountId.text.trim())
    /** The console as the start page knows it, at this address; null for one added by hand. */
    readonly property var found: {
        const address = hostField.text.trim();
        for (let i = 0; i < Chiaki.hosts.length; ++i) {
            const h = Chiaki.hosts[i];
            if (address && h.address === address && !h.gameComputer && !h.registered)
                return { index: i, name: h.name, duid: h.duid || "" };
        }
        return null;
    }
    readonly property string consoleName: found ? found.name : ""
    /** The PSN account signed in here knows this console: it can be registered without a number. */
    readonly property bool knownToPsn: !!found && found.duid.length > 0
    readonly property bool signedIn: usesOnlineId ? onlineId.text.trim().length > 0 : accountId.text.trim().length > 0
    /** The rest of the fields: shown at once where the address is still missing. */
    property bool more: false
    // The account ID of the PSN login, at once and again on coming back (from the login)
    function fillAccountId() {
        if (Chiaki.settings.psnAccountId && !accountId.text)
            accountId.text = Chiaki.settings.psnAccountId;
    }
    Component.onCompleted: {
        fillAccountId();
        more = hostField.text.trim().length === 0;
    }
    QQC.StackView.onActivated: fillAccountId()
    onAccepted: {
        let psnId = usesOnlineId ? onlineId.text.trim() : accountId.text.trim();
        let registerOk = Chiaki.registerHost(hostField.text.trim(), psnId, pin.text.trim(), cpin.text.trim(), hostField.text.trim() == "255.255.255.255", consoleTarget, function(msg, ok, done) {
            logDialog.add(msg, ok, done);
        });
        if (registerOk) {
            logDialog.begin();
            logDialog.open();
        }
    }

    /** One step: its number (0: none, for another way to do the same), or a tick once it is done. */
    component StepCard: C.Card {
        id: stepCard
        property int number: 0
        property bool done: false
        property string title
        default property alias content: stepBody.data
        Layout.fillWidth: true
        implicitHeight: stepBody.implicitHeight + 40

        Rectangle {
            visible: stepCard.number > 0 || stepCard.done
            x: 20
            y: 18
            width: 32
            height: 32
            radius: 16
            color: stepCard.done ? C.Theme.goodButton : Qt.rgba(140 / 255, 82 / 255, 1, 0.22)

            Text {
                anchors.centerIn: parent
                visible: !stepCard.done
                textFormat: Text.PlainText
                text: stepCard.number
                color: "#d9c9ff"
                font.pixelSize: 15
                font.weight: Font.ExtraBold
            }

            C.Icon {
                anchors.centerIn: parent
                visible: stepCard.done
                iconName: "check"
                size: 16
                color: "#ffffff"
            }
        }

        ColumnLayout {
            id: stepBody
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                leftMargin: 68
                rightMargin: 22
                topMargin: 20
            }
            spacing: 10

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: stepCard.title
                color: C.Theme.text
                font.pixelSize: 17
                font.weight: Font.ExtraBold
            }
        }
    }

    component StepText: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        lineHeight: 1.15
        color: C.Theme.textSoft
        font.pixelSize: 14
    }

    component FieldLabel: Text {
        textFormat: Text.PlainText
        color: C.Theme.textSoft
        font.pixelSize: 13
        font.weight: Font.Bold
    }

    Item {
        // Keyboard and controller: whatever gets the focus is scrolled into view
        Connections {
            target: dialog.Window.window
            function onActiveFocusItemChanged() {
                const item = dialog.Window.window ? dialog.Window.window.activeFocusItem : null;
                if (!item)
                    return;
                let inside = false;
                for (let p = item; p; p = p.parent) {
                    if (p === flick.contentItem) {
                        inside = true;
                        break;
                    }
                }
                if (!inside)
                    return;
                const top = item.mapToItem(flick.contentItem, 0, 0).y - 24;
                const bottom = top + item.height + 48;
                const max = Math.max(0, flick.contentHeight - flick.height);
                // Near the top: all the way up, with the card's heading
                if (top < flick.contentY)
                    flick.contentY = top < 200 ? 0 : top;
                else if (bottom > flick.contentY + flick.height)
                    flick.contentY = Math.min(max, bottom - flick.height);
            }
        }

        Flickable {
            id: flick
            anchors.fill: parent
            contentWidth: width
            contentHeight: card.implicitHeight + 56
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            QQC.ScrollIndicator.vertical: QQC.ScrollIndicator { }

            ColumnLayout {
                id: card
                anchors.horizontalCenter: parent.horizontalCenter
                y: 28
                width: Math.min(640, flick.width - 32)
                spacing: 14

                // ---------------------------------------- 1: the PlayStation account

                StepCard {
                    number: 1
                    done: dialog.signedIn
                    title: dialog.usesOnlineId ? qsTr("Your PlayStation name") : qsTr("Sign in to PlayStation")

                    RowLayout {
                        Layout.fillWidth: true
                        visible: !dialog.usesOnlineId
                        spacing: 12

                        StepText {
                            text: dialog.signedIn ? qsTr("Done: the app has your account ID, never your password.")
                                                  : qsTr("On Sony's own page: the app gets your account ID, never your password.")
                        }

                        C.PillButton {
                            visible: dialog.signedIn
                            small: true
                            text: qsTr("Change")
                            onClicked: {
                                dialog.more = true;
                                accountId.forceActiveFocus(Qt.TabFocusReason);
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        visible: !dialog.usesOnlineId && !dialog.signedIn
                        spacing: 8

                        C.PillButton {
                            id: loginButton
                            kind: "primary"
                            small: true
                            text: qsTr("Sign in")
                            // On macOS and Linux the login opens in the browser
                            iconName: Qt.platform.os === "osx" || Qt.platform.os === "linux" ? "external" : ""
                            iconAfter: true
                            // The whole sign-in, not only the account ID: with it the app may know this console already
                            onClicked: root.showPSNTokenDialog(false)
                            firstInFocusChain: true
                            KeyNavigation.right: lookupButton
                        }

                        C.PillButton {
                            id: lookupButton
                            small: true
                            text: qsTr("Look it up by my PSN name")
                            onClicked: stack.push(psnLoginDialogComponent, {login: false, callback: (id) => accountId.text = id})
                            KeyNavigation.left: loginButton
                        }
                    }

                    C.Field {
                        id: onlineId
                        Layout.fillWidth: true
                        visible: dialog.usesOnlineId
                        Accessible.name: qsTr("PSN online ID")
                        hint: qsTr("Your PSN name; capitals count")
                        echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                    }
                }

                // ---------------------------------------- the account knows this console: no number needed

                StepCard {
                    visible: dialog.knownToPsn
                    number: 2
                    title: qsTr("Your account knows this console")

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        StepText {
                            text: dialog.isPs4 ? qsTr("The app registers it by itself, if it is the main PS4 of your account. Or use the number below.")
                                               : qsTr("The app registers it by itself. Or use the number below.")
                        }

                        C.PillButton {
                            kind: "primary"
                            small: true
                            text: qsTr("Register by itself")
                            onClicked: Chiaki.registerByPsn(dialog.found.index)
                        }
                    }
                }

                // ---------------------------------------- 2: where the console shows the number

                StepCard {
                    number: dialog.knownToPsn ? 0 : 2
                    title: dialog.isPs4 ? qsTr("On the PS4, open this page") : qsTr("On the PS5, open this page")

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            id: path
                            model: dialog.isPs4 ? [qsTr("Settings"), qsTr("Remote Play Connection Settings"), qsTr("Enable Remote Play: on"), qsTr("Add Device")]
                                                : [qsTr("Settings"), qsTr("System"), qsTr("Remote Play"), qsTr("Enable Remote Play: on"), qsTr("Link Device")]

                            Row {
                                id: stop
                                required property string modelData
                                required property int index
                                spacing: 8

                                C.Keycap {
                                    text: stop.modelData
                                }

                                C.Icon {
                                    visible: stop.index < path.count - 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    iconName: "chevron-right"
                                    size: 14
                                    color: C.Theme.textDim
                                }
                            }
                        }
                    }

                    StepText {
                        text: qsTr("It shows an 8-digit number, valid for a few minutes.")
                    }
                }

                // ---------------------------------------- 3: the number

                StepCard {
                    number: dialog.knownToPsn ? 0 : 3
                    done: pin.acceptableInput
                    title: qsTr("Type the number here")

                    C.Field {
                        id: pin
                        Layout.fillWidth: true
                        Accessible.name: qsTr("Number from the console")
                        hint: qsTr("8 digits")
                        validator: RegularExpressionValidator { regularExpression: /[0-9]{8}/ }
                        inputMethodHints: Qt.ImhDigitsOnly
                        echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                        // The last thing to do: Return goes on, as the button above
                        // (while the field only has the focus, Return opens it for typing: TextField.qml)
                        Keys.onReturnPressed: (event) => goOn(event)
                        Keys.onEnterPressed: (event) => goOn(event)
                        function goOn(event) {
                            if (!readOnly && dialog.buttonEnabled)
                                dialog.accepted();
                            else
                                event.accepted = false;
                        }
                    }
                }

                // ---------------------------------------- everything the app usually knows by itself

                C.PillButton {
                    id: moreButton
                    Layout.alignment: Qt.AlignLeft
                    small: true
                    iconName: dialog.more ? "chevron-down" : "chevron-right"
                    text: qsTr("More: address, PS4, login PIN")
                    onClicked: dialog.more = !dialog.more
                }

                C.Card {
                    Layout.fillWidth: true
                    visible: dialog.more
                    implicitHeight: moreColumn.implicitHeight + 40

                    ColumnLayout {
                        id: moreColumn
                        anchors {
                            left: parent.left
                            right: parent.right
                            top: parent.top
                            margins: 20
                        }
                        spacing: 6

                        FieldLabel {
                            text: qsTr("Console address")
                        }

                        C.Field {
                            id: hostField
                            Layout.fillWidth: true
                            Accessible.name: qsTr("Console address")
                            hint: qsTr("IP address or host name")
                            echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: hostField.text.trim() == "255.255.255.255"
                            text: qsTr("This address looks for the console on this network.")
                            wrapMode: Text.WordWrap
                            color: C.Theme.textDim
                            font.pixelSize: 12
                        }

                        FieldLabel {
                            Layout.topMargin: 10
                            text: qsTr("Console")
                        }

                        C.Segmented {
                            id: consoleChoice
                            Layout.fillWidth: true
                            Accessible.name: qsTr("Console")
                            model: [qsTr("PS5"), qsTr("PS4")]
                            currentIndex: dialog.isPs4 ? 1 : 0
                            onActivated: (index) => dialog.consoleTarget = index === 0 ? 1000100 : dialog.ps4Target
                        }

                        // The PS4 registers differently by its system software
                        FieldLabel {
                            Layout.topMargin: 10
                            visible: dialog.isPs4
                            text: qsTr("PS4 system software")
                        }

                        C.Segmented {
                            id: firmwareChoice
                            readonly property var targets: [1000, 900, 800]
                            Layout.fillWidth: true
                            visible: dialog.isPs4
                            Accessible.name: qsTr("PS4 system software")
                            model: [qsTr("8.0 or newer"), qsTr("7.0 to 7.55"), qsTr("Older than 7.0")]
                            currentIndex: Math.max(0, targets.indexOf(dialog.consoleTarget))
                            onActivated: (index) => {
                                dialog.ps4Target = targets[index];
                                dialog.consoleTarget = targets[index];
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: dialog.isPs4
                            text: qsTr("The version is in Settings → System → System Information on the PS4.")
                            wrapMode: Text.WordWrap
                            color: C.Theme.textDim
                            font.pixelSize: 12
                        }

                        FieldLabel {
                            Layout.topMargin: 10
                            visible: !dialog.usesOnlineId
                            text: qsTr("PSN account ID")
                        }

                        C.Field {
                            id: accountId
                            Layout.fillWidth: true
                            visible: !dialog.usesOnlineId
                            Accessible.name: qsTr("PSN account ID")
                            hint: qsTr("Filled in by signing in")
                            echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                        }

                        FieldLabel {
                            Layout.topMargin: 10
                            text: qsTr("Login PIN, if you use one")
                        }

                        C.Field {
                            id: cpin
                            Layout.fillWidth: true
                            Accessible.name: qsTr("Login PIN")
                            hint: qsTr("4 digits, or empty")
                            validator: RegularExpressionValidator { regularExpression: /^$|[0-9]{4}/ }
                            inputMethodHints: Qt.ImhDigitsOnly
                            echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                            lastInFocusChain: true
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    wrapMode: Text.WordWrap
                    color: C.Theme.textDim
                    font.pixelSize: 13
                    text: qsTr("Needed once per console.")
                }
            }
        }

        // While registering: the steps, the log behind Show details; Done, Close or Cancel goes back
        C.ProgressDialog {
            id: logDialog
            kicker: qsTr("Your consoles")
            workingIcon: "console"
            workingTitle: qsTr("Registering the console")
            doneTitle: qsTr("Registered")
            failedTitle: qsTr("Not registered")
            doneText: qsTr("The console is ready to play and to host.")
            failedText: qsTr("Keep the screen with the 8-digit number open on the console, check the number and try again. It is valid for a few minutes.")
            steps: [
                { text: hostField.text.trim() === "255.255.255.255" ? qsTr("Finding the console on this network")
                      : Chiaki.settings.streamerMode ? qsTr("Reaching the console")
                      : qsTr("Reaching the console at %1").arg(hostField.text.trim()),
                  doneWhen: /connected to|received search response/i },
                { text: qsTr("Checking the number from the console"), doneWhen: /successfully received response/i },
                { text: qsTr("Saving it in the app") }
            ]
            secret: Chiaki.settings.streamerMode ? hostField.text.trim() : ""
            onClosed: stack.pop();
        }

        Component {
            id: psnLoginDialogComponent
            PSNLoginDialog { }
        }
    }
}
