// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The browser sources in the simulator (scripts/sources-check.sh, --sources ADDRESS): mobile/scripts/source-page.html
// from this Mac on both pictures of a stream that nobody gets. The wide one has the page itself, the upright one a
// picture of it (LiveWebPages.swift). The log says whether its colours are where they belong in both, over them no
// alert, and how high its tone is; the pictures are left in the app's Documents, and the same words in
// sources-test.txt there: the simulator's log can lose them.

import UIKit

enum LiveSourcesTest {
    private static var started = false
    private static var crossings = 0, frames = 0, rate = 0, last: Int16 = 0

    static func run(_ address: String) {
        guard !started else { return }
        started = true
        if let words { try? Data().write(to: words) }
        LiveSettings.set("sources/list", liveJson([["id": "test", "address": address, "on": true, "where": "both", "page": [800, 400],
                                                    "wide": [960, 540, 640, 320], "upright": [140, 1000, 800, 400], "sound": true, "volume": 100] as [String: Any]]))
        LiveWebPages.shared.overheard = heard
        LiveStream.shared.showPictures()
        // A slow machine needs longer than 20 s until the page is there: up to 100
        let until = Date() + 100
        DispatchQueue.main.asyncAfter(deadline: .now() + 20) {
            look(.wide, x: 960, y: 540, w: 640, until) { look(.upright, x: 140, y: 1000, w: 800, until) {
                tell("the page: \(LiveWebPages.shared.states)")
                // A page that has only just come has said little yet
                DispatchQueue.main.asyncAfter(deadline: .now() + 4) {
                    if frames == 0 { tell("no sound came") } else {
                        let pitch = Double(crossings) / 2 * Double(rate) / Double(frames)
                        say(abs(pitch - 1000) < 10, String(format: "its tone: %.0f Hz in %.1f s of sound", pitch, Double(frames) / Double(rate)))
                    }
                    tell("the end")
                }
            } }
        }
    }

    private static func say(_ ok: Bool, _ what: String) { tell("\(ok ? "ok" : "FAILED"): \(what)") }

    private static var words: URL? {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first?.appendingPathComponent("sources-test.txt")
    }

    private static func tell(_ what: String) {
        NSLog("ControlTogether: sources test: %@", what)
        guard let words, let file = try? FileHandle(forWritingTo: words) else { return }
        file.seekToEndOfFile()
        file.write(Data((what + "\n").utf8))
        file.closeFile()
    }

    /// What pagesound.js sent: how often its left side goes from below to above and back.
    private static func heard(_ message: String) {
        let parts = message.split(separator: "|")
        guard parts.count == 6, parts[1] == "s", let r = Int(parts[3]), r > 0, let bytes = Data(base64Encoded: String(parts[5])) else { return }
        rate = r
        bytes.withUnsafeBytes { raw in
            let pcm = raw.bindMemory(to: Int16.self)
            for i in stride(from: 0, to: pcm.count, by: 2) {
                if (pcm[i] < 0) != (last < 0) { crossings += 1 }
                last = pcm[i]
            }
            frames += pcm.count / 2
        }
    }

    /// Looks at a picture every 3 s until the page is in it, or `until`; then says what is there.
    private static func look(_ shape: LiveShape, x: Double, y: Double, w: Double, _ until: Date, _ next: @escaping () -> Void) {
        func again() { DispatchQueue.main.asyncAfter(deadline: .now() + 3) { look(shape, x: x, y: y, w: w, until, next) } }
        LiveStream.shared.preview(shape) { image in
            if image == nil, Date() < until { return again() }
            guard let image, let ctx = CGContext(data: nil, width: image.width, height: image.height, bitsPerComponent: 8, bytesPerRow: image.width * 4,
                                                 space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else {
                say(false, "no \(shape) picture")
                return next()
            }
            ctx.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
            let bytes = ctx.data!.assumingMemoryBound(to: UInt8.self)
            let unit = Double(image.width) / (shape == .upright ? 1080 : 1920)
            // Points of the page (800 x 400), and what is there: red, green, the white corner, nothing
            func colour(_ px: Double, _ py: Double) -> [Int] {
                let i = Int((y + py * w / 800) * unit) * image.width + Int((x + px * w / 800) * unit)
                return (0..<3).map { Int(bytes[i * 4 + $0]) }
            }
            func near(_ a: [Int], _ b: [Int]) -> Bool { zip(a, b).allSatisfy { abs($0 - $1) < 70 } }
            let got = [colour(200, 250), colour(600, 250), colour(750, 350), colour(400, 50)]
            let right = near(got[0], [255, 0, 0]) && near(got[1], [0, 255, 0]) && near(got[2], [255, 255, 255]) && !near(got[3], [255, 0, 0]) && !near(got[3], [0, 255, 0])
            if !right, Date() < until { return again() }
            if let png = UIImage(cgImage: image).pngData(), let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first {
                try? png.write(to: folder.appendingPathComponent("sources-\(shape).png"))
            }
            say(right, "the \(shape) picture, \(image.width) x \(image.height): \(got)")
            next()
        }
    }
}
