#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
Makes coplay/assets/try.bin: the picture and sound of "Try it with your phone" (coplay/tryroom.h).

    python3 scripts/tryclip/make.py

Six seconds that loop: the app's game scene with its words (words.html, drawn by Google Chrome without
a window), the two players' rings going round, and the page's chime twice. H.264 as a console sends it
(the parameter sets on their own, one buffer per picture) and Opus in frames of 10 ms, so that no
system needs an encoder for it. Needs Google Chrome and ffmpeg with libx264 and libopus.

The file: "CTTRY1", width, height (16 bit each, big endian), frames a second (8 bit), then items: what
it is (8 bit: 0 the parameter sets, 1 a key frame, 2 another picture, 3 ten milliseconds of sound), its
length (32 bit) and its bytes, in the order they are sent.
"""
import math
import os
import struct
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
W, H, FPS, SECONDS = 960, 540, 30, 6
RINGS = [("0x8c52ff", 0.0), ("0x00f2ff", 0.5)]  # the two players, opposite each other


def ring(colour, path):
    """A ring of 76 pixels in one colour, soft at its edges."""
    r, g, b = (int(colour[i:i + 2], 16) for i in (2, 4, 6))
    d = "hypot(X-38,Y-38)"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=black@0:s=76x76,format=rgba", "-vf",
                    f"geq=r={r}:g={g}:b={b}:a='255*clip(1-abs({d}-28)/5+0.6,0,1)'", "-frames:v", "1", path], check=True)


def ogg_packets(data):
    """The packets of an Ogg file, without Opus' two headers."""
    packets, part, pos = [], b"", 0
    while pos < len(data):
        assert data[pos:pos + 4] == b"OggS"
        count = data[pos + 26]
        sizes = data[pos + 27:pos + 27 + count]
        pos += 27 + count
        for size in sizes:
            part += data[pos:pos + size]
            pos += size
            if size < 255:
                packets.append(part)
                part = b""
    return packets[2:]


def nals(data):
    starts = []
    i = data.find(b"\0\0\1")
    while i >= 0:
        starts.append(i - 1 if i and data[i - 1] == 0 else i)
        i = data.find(b"\0\0\1", i + 3)
    return [data[a:b] for a, b in zip(starts, starts[1:] + [len(data)])]


def kind(nal):
    return nal[nal.index(b"\1") + 1] & 0x1F


with tempfile.TemporaryDirectory() as tmp:
    still = os.path.join(tmp, "still.png")
    subprocess.run([CHROME, "--headless=new", "--hide-scrollbars", "--allow-file-access-from-files", "--user-data-dir=" + tmp + "/chrome",
                    f"--window-size={W},{H}", "--virtual-time-budget=3000", "--screenshot=" + still, "file://" + HERE + "/words.html"],
                   check=True, stderr=subprocess.DEVNULL)
    inputs, chain, last = ["-loop", "1", "-framerate", str(FPS), "-i", still], [], "0:v"
    for n, (colour, phase) in enumerate(RINGS, 1):
        path = os.path.join(tmp, f"ring{n}.png")
        ring(colour, path)
        inputs += ["-loop", "1", "-framerate", str(FPS), "-i", path]
        angle = f"2*PI*(t/{SECONDS}+{phase})"
        chain.append(f"[{last}][{n}:v]overlay=x='{W / 2 - 38}+92*cos({angle})':y='{H / 2 + 28}+30*sin({angle})':eval=frame[v{n}]")
        last = f"v{n}"
    h264 = os.path.join(tmp, "v.h264")
    # A key frame each second: whoever joins, or lost something, waits no longer for the next
    subprocess.run(["ffmpeg", "-v", "error", "-y", *inputs, "-filter_complex", ";".join(chain), "-map", f"[{last}]", "-t", str(SECONDS),
                    "-c:v", "libx264", "-profile:v", "main", "-preset", "veryslow", "-crf", "27", "-pix_fmt", "yuv420p", "-bf", "0",
                    "-x264-params", f"keyint={FPS}:min-keyint={FPS}:scenecut=0:repeat-headers=1:sliced-threads=0:slices=1", "-f", "h264", h264], check=True)
    opus = os.path.join(tmp, "a.ogg")
    chime = os.path.join(ROOT, "web/sounds/chime.flac")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", chime, "-filter_complex",
                    "[0:a]aresample=48000,aformat=channel_layouts=stereo,volume=0.7,asplit[a][b];[a]adelay=500:all=1[c];[b]adelay=3500:all=1[d];"
                    f"[c][d]amix=normalize=0,apad,atrim=0:{SECONDS}", "-c:a", "libopus", "-b:a", "64k", "-frame_duration", "10", "-application", "audio",
                    "-f", "ogg", opus], check=True)
    sound = ogg_packets(open(opus, "rb").read())[:SECONDS * 100]
    pictures, sets, config = [], b"", b""
    for nal in nals(open(h264, "rb").read()):
        if kind(nal) in (7, 8):
            sets += nal
        elif kind(nal) in (1, 5):
            if sets:
                assert not config or config == sets
                config, sets = sets, b""
            pictures.append((1 if kind(nal) == 5 else 2, nal))
    assert len(pictures) == FPS * SECONDS and pictures[0][0] == 1 and len(sound) == SECONDS * 100

    out = b"CTTRY1" + struct.pack(">HHB", W, H, FPS)
    item = lambda what, data: struct.pack(">BI", what, len(data)) + data
    out += item(0, config)
    sent = 0
    for n, (what, data) in enumerate(pictures):
        out += item(what, data)
        due = math.floor((n + 1) * 100 / FPS)
        while sent < due:
            out += item(3, sound[sent])
            sent += 1
    with open(os.path.join(ROOT, "coplay/assets/try.bin"), "wb") as f:
        f.write(out)
    print(f"coplay/assets/try.bin: {len(out)} bytes, pictures {sum(len(d) for _, d in pictures)}, sound {sum(map(len, sound))}")
    keep = os.environ.get("KEEP")
    if keep:
        os.replace(h264, keep)
