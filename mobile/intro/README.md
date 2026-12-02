# The intro film for the apps

`raw/intro_wide.mp4` (1280 x 720) and `raw/intro_tall.mp4` (720 x 1280, for a phone held upright)
are the desktop app's intro film (`gui/src/qml/intro`) in its words for phones, tablets and TVs
(`mobile=1`: one's PlayStation, one's game computer and this device instead of this computer and
an Xbox), rendered with `scripts/intro` (see its README). The Android app takes this folder as a
resource folder (`app/build.gradle.kts`), the iOS app bundles the two files (`project.yml`).

Rendered again after the film changes (from the top of the repository, with filmshot built and its
resources next to it):

    TAGS=setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv
    build/filmshot/filmshot scripts/intro/stage.qml 640 360 raw 30 0 54.34 mobile=1 \
      | ffmpeg -f rawvideo -pix_fmt rgba -s 1280x720 -r 30 -i - -i gui/res/sounds/intro.flac \
               -vf "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,$TAGS" \
               -c:v libx264 -preset slow -crf 25 -x264-params aq-mode=3 -c:a aac -b:a 112k \
               -movflags +faststart -shortest mobile/intro/raw/intro_wide.mp4
    # the same with "360 640 … tall=1 mobile=1", -s 720x1280, into raw/intro_tall.mp4

The apps press the film's doors where it draws them at its end (Host a game, Join a friend, Watch
again): `ui/Intro.kt` and the iOS app's intro keep their places as parts of the picture. A change
to the end of the film needs them measured again.
