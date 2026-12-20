#!/bin/zsh
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# render.sh [--website <website folder>] [picture …]
#
# The README's pictures of the app (docs/images/screenshots), rendered from the app's own QML
# with the demonstration data of qml/org/streetpea/chiaking/Chiaki.qml, and of the web page and
# the OBS overlay (page.py, obs.py): see README.md here. With --website also the website's
# copies (img/app/*.webp), and the README's four drawings (drawings.html). Pictures named after
# the options (a page of shot.qml, "people", "scenes", "web-rooms", "clip", "obs" or "drawings"): only those.
set -e
cd ${0:A:h}/../..
ROOT=$PWD
APPSHOT=${APPSHOT:-$ROOT/build/appshot/appshot}
OUT=$ROOT/docs/images/screenshots
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
WEBSITE=""
if [[ $1 == --website ]]; then
	WEBSITE=$2
	shift 2
fi
[[ -x $APPSHOT ]] || { print -u2 "No $APPSHOT: build it first (scripts/appshot/README.md)"; exit 1; }

# page of shot.qml → file name (README), and whether the website shows it
typeset -A FILES=(
	start start-page
	host host
	rooms public-rooms
	stream playing
	stream-menu stream-menu
	stream-turns who-plays
	stream-chat chat
	stream-friends friends
	settings:live settings
	stream-overlays overlay-options
	stream-arrange arrange
	stream-twitch twitch-elements
)
WEB=(public-rooms)
ORDER=(people start host rooms stream stream-menu stream-turns stream-chat stream-friends settings:live stream-overlays stream-arrange
	stream-twitch scenes web-rooms clip obs drawings)
(( $# )) && ORDER=($@)

# the app's version, as the start page's corner and the stream menu show it (CMakeLists.txt)
part() { sed -n "s/^set(PSRPT_VERSION_$1 \([0-9]*\))/\1/p" CMakeLists.txt }
VERSION=${APPSHOT_VERSION:-$(part MAJOR).$(part MINOR).$(part PATCH)}

TMP=$(mktemp -d)
trap 'rm -rf $TMP' EXIT
run() { # run <stage.qml> <width> <height> <out.png> <page>: one picture of the app's QML
	FILMSHOT_SETTLE=${SETTLE:-4000} APPSHOT_VERSION=$VERSION \
	QML_IMPORT_PATH=$ROOT/scripts/appshot/qml:$ROOT/gui/src/qml QT_QUICK_CONTROLS_STYLE=ControlTogetherStyle \
	QT_QUICK_CONTROLS_CONF=$ROOT/gui/src/qml/qtquickcontrols2.conf \
		$APPSHOT $1 $2 $3 shot $4 0 page=$5 >$4.log 2>&1 || { cat $4.log; exit 1; }
}

for page in $ORDER; do
	case $page in
	people)
		# the people's pictures and webcams first: every other picture shows them
		python3 scripts/appshot/people.py | sed "s#^#people → scripts/appshot/#"
		continue ;;
	scenes)
		# Starting soon and Thanks for watching side by side, each 1920 x 1080 as in the stream
		FILMSHOT_DPR=1 run scripts/appshot/scene.qml 1920 1080 $TMP/starting.png scene:starting
		FILMSHOT_DPR=1 run scripts/appshot/scene.qml 1920 1080 $TMP/ending.png scene:ending
		ffmpeg -v error -y -i $TMP/starting.png -i $TMP/ending.png -filter_complex "[0][1]hstack,scale=2576:-2" -q:v 3 $OUT/stream-scenes.jpg
		print "scenes → docs/images/screenshots/stream-scenes.jpg"
		continue ;;
	web-rooms)
		python3 scripts/appshot/page.py $OUT/web-rooms.jpg ${WEBSITE:+$WEBSITE/img/app/web-rooms.webp} | sed "s#^$ROOT/##; s#^#web-rooms → #"
		continue ;;
	clip)
		# The window "Your clip" with a clip of the website's game: only with the website's folder
		[[ -n $WEBSITE ]] || { print "clip: needs --website, left as it is"; continue; }
		node scripts/appshot/clip/clip.mjs --site $WEBSITE --out $TMP/clip --shot $TMP/clip.png=wide:People
		sips -Z 1600 -s format jpeg -s formatOptions 86 $TMP/clip.png --out $OUT/clip.jpg >/dev/null
		print "clip → docs/images/screenshots/clip.jpg"
		continue ;;
	obs)
		python3 scripts/appshot/obs.py $OUT/obs-overlay.jpg | sed "s#^$ROOT/##; s#^#obs → #"
		continue ;;
	drawings)
		# drawings.html, each drawing as high as it is (the page says so in data-h), 2000 pixels wide
		for d in use-cases how-it-works quick-start play-modes; do
			url="file://$ROOT/scripts/appshot/drawings.html?d=$d"
			h=$("$CHROME" --headless=new --allow-file-access-from-files --user-data-dir=$TMP/chrome --window-size=1000,300 \
				--virtual-time-budget=2000 --dump-dom $url 2>/dev/null | sed -n 's/.*data-h="\([0-9]*\)".*/\1/p')
			[[ -n $h ]] || { print -u2 "drawings.html?d=$d said no height"; exit 1; }
			"$CHROME" --headless=new --hide-scrollbars --allow-file-access-from-files --force-device-scale-factor=2 \
				--user-data-dir=$TMP/chrome --window-size=1000,$h --virtual-time-budget=2000 --screenshot=$ROOT/docs/images/$d.png $url 2>/dev/null
			print "drawings → docs/images/$d.png"
		done
		continue ;;
	esac
	name=${FILES[$page]}
	[[ -n $name ]] || { print -u2 "unknown page $page"; exit 1; }
	# 1280 x 800 points, two pixels each; long enough for the pages to slide in and the
	# stream view's windows to open (shot.qml)
	run scripts/appshot/shot.qml 1280 800 $TMP/$name.png $page
	# 1600 pixels wide: sharp at the README's 820 points on a Retina screen
	sips -Z 1600 -s format jpeg -s formatOptions 86 $TMP/$name.png --out $OUT/$name.jpg >/dev/null
	print "$page → docs/images/screenshots/$name.jpg"
	if [[ -n $WEBSITE && ${WEB[(Ie)$name]} -gt 0 ]]; then
		sips -Z 1600 $TMP/$name.png --out $TMP/$name-1600.png >/dev/null
		cwebp -quiet -q 82 $TMP/$name-1600.png -o $WEBSITE/img/app/$name.webp
		print "  and $WEBSITE/img/app/$name.webp"
	fi
done
