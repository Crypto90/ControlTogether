import QtQuick

// A long task over the window (registering a console, adding to Steam, logging in to PSN): its
// steps or what it does now, a bar while it works, how it ended (done, or where it stopped and
// why), and the task's own log behind Show details, opened by itself when it fails.
// add(msg, ok, done) takes the task's callback as it comes; begin() before it starts (again).
ModalDialog {
    id: task
    /** The title while it works, once it is done, when it failed. */
    property string workingTitle
    property string doneTitle
    property string failedTitle
    /** The sentence under the title for each; "" for none. */
    property string workingText
    property string doneText
    property string failedText
    /** The badge's icon while it works; done and failed show their kind's. */
    property string workingIcon
    /** Beside the turning ring while it works, where there are no steps. */
    property string status
    /** The steps: [{ text, doneWhen: a RegExp the log matches once the step is done }]; [] for none. */
    property var steps: []
    property string log: ""
    property bool allDone: false
    property bool succeeded: false
    /** Text the box never shows (streamer mode: the console's address); the log keeps it behind dots. */
    property string secret: ""
    /** The log as shown: with the secret behind dots. */
    readonly property string shownLog: secret.length > 0 ? log.split(secret).join("•••") : log

    /** Why it stopped: the task's last error line, else its last line, without the "[E] " in front. */
    readonly property string reason: {
        const lines = shownLog.split("\n").filter(l => l.trim().length > 0);
        let pick = "";
        for (let i = lines.length - 1; i >= 0 && pick === ""; i--) {
            if (/^\[E\]/.test(lines[i]))
                pick = lines[i];
        }
        if (pick === "" && lines.length > 0)
            pick = lines[lines.length - 1];
        return pick.replace(/^\[[A-Z]\]\s*/, "");
    }

    readonly property var stepItems: {
        let reached = 0;
        for (let i = 0; i < steps.length; i++) {
            if (steps[i].doneWhen && steps[i].doneWhen.test(log))
                reached = i + 1;
        }
        if (allDone && succeeded)
            reached = steps.length;
        const out = [];
        for (let i = 0; i < steps.length; i++) {
            const state = i < reached ? "done" : i === reached ? (allDone ? "failed" : "now") : "todo";
            out.push({ text: steps[i].text, state: state, note: state === "failed" ? reason : state === "now" ? qsTr("a moment") : "" });
        }
        return out;
    }

    function begin() {
        log = "";
        allDone = false;
        succeeded = false;
        logBox.expanded = false;
    }

    function add(msg, ok, done) {
        if (msg && msg.length > 0)
            log += msg + "\n";
        if (done) {
            succeeded = ok;
            allDone = true;
        }
    }

    readonly property bool failed: allDone && !succeeded
    // A failure in one of the steps opens the log (without steps the reason shows on its own),
    // except where nothing private may show (streamer mode)
    onFailedChanged: logBox.expanded = failed && steps.length > 0 && secret.length === 0

    kind: !allDone ? "question" : succeeded ? "done" : "warning"
    iconName: allDone ? "" : workingIcon
    title: !allDone ? workingTitle : succeeded ? doneTitle : failedTitle
    text: !allDone ? workingText : succeeded ? doneText : failedText
    primaryText: allDone ? (succeeded ? qsTr("Done") : qsTr("Close")) : ""
    secondaryText: allDone ? "" : qsTr("Cancel")

    ProgressSteps {
        visible: task.steps.length > 0
        items: task.stepItems
    }

    DetailLine {
        visible: task.allDone && !task.succeeded && task.steps.length === 0 && task.reason.length > 0
        detail: task.reason
    }

    LogBox {
        id: logBox
        status: !task.allDone && task.steps.length === 0 ? task.status : ""
        working: !task.allDone
        log: task.shownLog
    }
}
