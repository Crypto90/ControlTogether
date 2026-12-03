// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The simulator test's check of Settings › Picture's renderer (mobile.yml): three screenshots of the
// app's colour bars (--render-test), drawn by the renderer with the Fast preset, with High quality
// and with Fast and Your screen's brightness curve on Linear. The middle of the picture in each, its
// mean brightness (0 to 255): High quality keeps it, Linear darkens it, as on the desktop.
//
//   swift render-check.swift fast.png high-quality.png linear.png

import CoreGraphics
import Foundation
import ImageIO

func mean(_ path: String) -> Double? {
    guard let source = CGImageSourceCreateWithURL(URL(fileURLWithPath: path) as CFURL, nil),
          let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
    let w = image.width, h = image.height
    // The middle: half the width, an eighth of the height (inside the picture, whichever way the screen is turned)
    let crop = CGRect(x: w / 4, y: h * 7 / 16, width: w / 2, height: h / 8)
    guard let part = image.cropping(to: crop) else { return nil }
    let cw = part.width, ch = part.height
    var pixels = [UInt8](repeating: 0, count: cw * ch * 4)
    guard let context = CGContext(data: &pixels, width: cw, height: ch, bitsPerComponent: 8, bytesPerRow: cw * 4,
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
    context.draw(part, in: CGRect(x: 0, y: 0, width: cw, height: ch))
    var sum = 0.0
    for i in stride(from: 0, to: pixels.count, by: 4) {
        sum += 0.2126 * Double(pixels[i]) + 0.7152 * Double(pixels[i + 1]) + 0.0722 * Double(pixels[i + 2])
    }
    return sum / Double(cw * ch)
}

let args = CommandLine.arguments
guard args.count == 4, let fast = mean(args[1]), let hq = mean(args[2]), let linear = mean(args[3]) else {
    print("A screenshot could not be read")
    exit(1)
}
print(String(format: "The middle of the picture, its mean brightness: Fast %.1f, High quality %.1f, Fast for a linear screen %.1f", fast, hq, linear))
if fast < 20 { print("The picture is (nearly) black with Fast"); exit(1) }
if abs(hq - fast) > 10 { print(String(format: "High quality changed the brightness by %.1f (at most 10)", abs(hq - fast))); exit(1) }
if linear > fast - 15 { print("Linear did not darken the picture (by at least 15)"); exit(1) }
print("As on the desktop: High quality keeps the brightness, a linear screen darkens the picture.")
