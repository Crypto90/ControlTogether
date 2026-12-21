#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
Writes the empty stand-ins of the app's C++ objects for scripts/appshot: every Q_PROPERTY of the
backend, its settings, the main window and the stream session as a QML property with an empty value
of its type, every Q_INVOKABLE as a function that returns one. Chiaki.qml fills in the demonstration
data on top of them. Run it again after the app gained properties:

    python3 scripts/appshot/stand-in.py
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent / "qml" / "org" / "streetpea" / "chiaking"

# header, its class, the QML file written
CLASSES = [
    ("gui/include/qmlbackend.h", "QmlBackend", "BackendBase.qml"),
    ("gui/include/qmlsettings.h", "QmlSettings", "SettingsBase.qml"),
    ("gui/include/qmlmainwindow.h", "QmlMainWindow", "WindowBase.qml"),
    ("gui/include/streamsession.h", "StreamSession", "SessionBase.qml"),
    # the backend's objects the stream menu and the friends panel read
    ("gui/include/livecontroller.h", "LiveController", "LiveBase.qml"),
    ("gui/include/livescenes.h", "LiveScenes", "ScenesBase.qml"),
    ("gui/include/twitch.h", "TwitchClient", "TwitchBase.qml"),
    ("gui/include/livealerts.h", "LiveAlerts", "AlertsBase.qml"),
    ("gui/include/twitchelements.h", "TwitchElements", "TwitchElementsBase.qml"),
    ("gui/include/vieweractions.h", "ViewerActions", "ViewerActionsBase.qml"),
    ("gui/include/keymouse.h", "KeyMouse", "KeyMouseBase.qml"),
    ("gui/include/friends.h", "FriendsClient", "FriendsBase.qml"),
    ("gui/include/liveskins.h", "LiveSkins", "SkinsBase.qml"),
    ("gui/include/clips.h", "Clips", "ClipsBase.qml"),
]

QML_IDENT = re.compile(r"^[a-z_][A-Za-z0-9_]*$")
RESERVED = {"objectName"}


def kind(cpp_type):
    """The QML property type and its empty value for a C++ type."""
    t = cpp_type.replace("const", "").replace("&", "").strip()
    if t == "bool":
        return "bool", "false"
    if t in ("int", "uint", "uint16_t", "uint32_t", "uint64_t", "qint64", "quint16", "quint32", "quint64", "unsigned", "long"):
        return "int", "0"
    if t in ("float", "double", "qreal"):
        return "real", "0"
    if t in ("QString", "QUrl", "QByteArray"):
        return "string", '""'
    if t in ("QStringList", "QVariantList") or t.startswith("QList<"):
        return "var", "[]"
    if t == "QVariantMap" or t.startswith("QMap<") or t.startswith("QHash<"):
        return "var", "({})"
    if t.endswith("*"):
        return "var", "null"
    if t == "QSize":
        return "size", "Qt.size(0, 0)"
    if t == "QVariant":
        return "var", "undefined"
    if t == "QColor":
        return "string", '"transparent"'
    if t == "void":
        return None, ""
    # an enum of the class (an int in QML)
    return "int", "0"


def class_body(text, name):
    """The text of `class <name> ... { ... };` (its first level)."""
    m = re.search(r"\bclass\s+" + name + r"\b[^;{]*\{", text)
    if not m:
        raise SystemExit(f"no class {name}")
    depth, i = 1, m.end()
    while depth and i < len(text):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    return text[m.end():i]


def members(header, name):
    text = (ROOT / header).read_text(encoding="utf-8")
    body = class_body(text, name)
    # block comments first: a line comment's "//" also stands in addresses inside them (psrpt://…)
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    body = re.sub(r"//[^\n]*", "", body)
    props = []
    for m in re.finditer(r"Q_PROPERTY\(\s*([^)]+?)\s*\b([A-Za-z_][A-Za-z0-9_]*)\s+(?:READ|MEMBER)\b", body):
        props.append((m.group(2), m.group(1)))
    funcs = []
    for m in re.finditer(r"Q_INVOKABLE\s+(?:static\s+)?(.+?)\s*\b([A-Za-z_][A-Za-z0-9_]*)\s*\(", body):
        funcs.append((m.group(2), m.group(1)))
    # signals: what follows "signals:" up to the next access specifier, as name and how many arguments
    sigs = []
    for block in re.finditer(r"\b(?:signals|Q_SIGNALS)\s*:(.*?)(?=\b(?:public|private|protected)\b(?:\s+slots)?\s*:|$)", body, re.S):
        for m in re.finditer(r"\bvoid\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)", block.group(1)):
            args = m.group(2).strip()
            depth, count = 0, (1 if args and args != "void" else 0)
            for ch in args:
                depth += {"<": 1, ">": -1}.get(ch, 0)
                if ch == "," and depth == 0:
                    count += 1
            sigs.append((m.group(1), count))
    return props, funcs, sigs


def write(header, name, out):
    props, funcs, sigs = members(header, name)
    lines = [
        "// Written by scripts/appshot/stand-in.py from " + header + " (class " + name + "): do not edit.",
        "// Every property with an empty value of its type; Chiaki.qml sets the demonstration data.",
        "import QtQuick",
        "QtObject {",
    ]
    seen = set()
    for prop, cpp in props:
        if prop in seen or not QML_IDENT.match(prop) or prop in RESERVED:
            continue
        seen.add(prop)
        qml, empty = kind(cpp)
        lines.append(f"    property {qml} {prop}: {empty}")
    for func, ret in funcs:
        if func in seen or not QML_IDENT.match(func):
            continue
        seen.add(func)
        qml, empty = kind(ret.replace("virtual", "").strip())
        lines.append(f"    function {func}() {{ return {empty or 'undefined'}; }}")
    props_named = {p for p, _ in props}
    for sig, count in sigs:
        # QML makes <property>Changed itself
        if sig in seen or not QML_IDENT.match(sig) or (sig.endswith("Changed") and sig[:-7] in props_named):
            continue
        seen.add(sig)
        lines.append(f"    signal {sig}(" + ", ".join(f"var a{i}" for i in range(count)) + ")")
    lines.append("}")
    (OUT / out).write_text("\n".join(lines) + "\n", encoding="utf-8")
    return len(seen)


def main():
    for header, name, out in CLASSES:
        print(f"{out}: {write(header, name, out)} members of {name}")


if __name__ == "__main__":
    main()
