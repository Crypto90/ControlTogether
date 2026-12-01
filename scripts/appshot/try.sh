#!/bin/zsh
# try.sh <page> <out.png> [w h]: one picture, with every QML warning that is not the Placebo dialogs'
cd ${0:A:h}/../..
FILMSHOT_SETTLE=${SETTLE:-900} APPSHOT_VERSION=${APPSHOT_VERSION:-0.9.1} QML_IMPORT_PATH=$PWD/scripts/appshot/qml:$PWD/gui/src/qml QT_QUICK_CONTROLS_STYLE=ControlTogetherStyle \
  QT_QUICK_CONTROLS_CONF=$PWD/gui/src/qml/qtquickcontrols2.conf ${APPSHOT:-$PWD/build/appshot/appshot} \
  scripts/appshot/shot.qml ${3:-1280} ${4:-800} shot $2 0 page=$1 2>&1 | sed -E "s#file://$PWD/##g" | grep -v -E 'Placebo|Material/Dialog.qml' | sort | uniq -c | sort -rn | head -${LINES_SHOWN:-30}
