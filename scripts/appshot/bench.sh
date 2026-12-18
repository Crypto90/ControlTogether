#!/bin/zsh
# bench.sh [name=value ...]: how smoothly a list of premium pieces scrolls (bench.qml), in a window on the screen
# for 11 seconds: how long the page took to make, then the frames' times while it scrolls. Needs the shop's data
# (python3 scripts/appshot/shopdata.py) and the skins' files (APPSHOT_SKINS, default build/looks-server/1.3.0/skins).
#   scripts/appshot/bench.sh view=shop                one shop with all its shelves
#   scripts/appshot/bench.sh view=shop only=plates    one shelf (looks, skins, plates, emotes, entrances, sets, ...)
#   scripts/appshot/bench.sh view=skins | view=style  Controller skins, Your style
cd ${0:A:h}/../..
APPSHOT_SKINS=${APPSHOT_SKINS:-$PWD/build/looks-server/1.3.0/skins} APPSHOT_SKIN_PUBKEY=${APPSHOT_SKIN_PUBKEY:-kF57pEeza3fAG7yGRxYH6Y5x5u-fBM2wB0jsH2KrLA0} \
  QML_XHR_ALLOW_FILE_READ=1 QML_IMPORT_PATH=$PWD/scripts/appshot/qml:$PWD/gui/src/qml QT_QUICK_CONTROLS_STYLE=ControlTogetherStyle \
  QT_QUICK_CONTROLS_CONF=$PWD/gui/src/qml/qtquickcontrols2.conf ${APPSHOT:-$PWD/build/appshot/appshot} \
  scripts/appshot/bench.qml ${W:-1280} ${H:-820} window ${SECONDS_RUN:-11} "$@" 2>&1 \
  | grep -E '^made |bench:|Error|error' | sed -E "s#file://$PWD/##g" | sort | uniq | head -${LINES_SHOWN:-12}
