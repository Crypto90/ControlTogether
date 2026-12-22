// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The chat's extras, as the desktop app's: a preview of the link one writes, made by one's own app
// only, once (gui/src/coplaylinkpreview.cpp: the page, at most 512 KB of it, or YouTube's oEmbed
// answer, then its picture, at most 4 MB, made a small JPEG; five seconds for all of it, without
// cookies), and :shortcodes: suggested while typing (the page's own list, in the core). The core
// reads the page (ct_link_preview_read) and turns :shortcodes: into emoji when the message goes out.

import CTCore
import SwiftUI
import UIKit

/// A message waiting for its preview or for the host: shown dimmed until it comes back.
struct PendingChat: Identifiable, Equatable {
    let id: Int
    let text: String
    var reply = 0
    /// Our number for it (its "up" when it comes back), once sent.
    var up = 0
}

/// A :shortcode: suggested while typing, and its emoji.
struct Shortcode: Hashable {
    let code: String
    let emoji: String
}

/// What a link's preview has: the page's words and its picture (a JPEG of at most 48 KB).
struct LinkPreviewResult {
    var url = ""
    var site = ""
    var title = ""
    var description = ""
    var jpeg: Data?
}

enum LinkPreview {
    /// The chat's text with its :shortcodes: and faces as emoji, as everybody will see it.
    static func emoji(_ text: String) -> String {
        var out = [CChar](repeating: 0, count: max(64, text.utf8.count * 2 + 64))
        let need = ct_chat_emoji(text, &out, out.count)
        if need > out.count {
            out = [CChar](repeating: 0, count: need)
            _ = ct_chat_emoji(text, &out, out.count)
        }
        return String(cString: out)
    }

    /// Suggestions for the :shortcode: being typed at the end of `text`: what it replaces, and the codes.
    static func suggestions(_ text: String) -> (query: String, codes: [Shortcode]) {
        guard text.contains(":") else { return ("", []) }
        var out = [CChar](repeating: 0, count: 2048)
        _ = ct_chat_shortcodes(text, &out, out.count)
        guard let data = String(cString: out).data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return ("", []) }
        let query = o["query"] as? String ?? ""
        let codes = (o["codes"] as? [[String: Any]] ?? []).map { Shortcode(code: $0["code"] as? String ?? "", emoji: $0["emoji"] as? String ?? "") }
        return query.isEmpty || !text.hasSuffix(query) ? ("", []) : (query, codes)
    }

    /// The text with the :shortcode: being typed at its end made the chosen emoji.
    static func choose(_ text: String, query: String, emoji: String) -> String {
        guard !query.isEmpty, text.hasSuffix(query) else { return text }
        return String(text.dropLast(query.count)) + emoji
    }

    /// The preview of the first link in `text`, or nil: in five seconds at most (without its picture when
    /// that is late), on the main thread.
    static func make(for text: String, done: @escaping (LinkPreviewResult?) -> Void) {
        var buf = [CChar](repeating: 0, count: 4096)
        _ = ct_chat_first_link(text, &buf, buf.count)
        let link = String(cString: buf)
        var fetch = [CChar](repeating: 0, count: 8192)
        guard !link.isEmpty, ct_link_preview_fetch(link, &fetch, fetch.count) != 0,
              let address = URL(string: String(cString: fetch)) else {
            DispatchQueue.main.async { done(nil) }
            return
        }
        let job = Job(done)
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) { job.finish() }
        Fetch.get(address, limit: 512 * 1024) { body, type in
            guard !body.isEmpty else { job.finish(); return }
            var out = [CChar](repeating: 0, count: 32 * 1024)
            let found = body.withUnsafeBytes { raw in
                ct_link_preview_read(link, type, raw.bindMemory(to: UInt8.self).baseAddress, body.count, &out, out.count)
            }
            guard found != 0, let data = String(cString: out).data(using: .utf8),
                  let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { job.finish(); return }
            let result = LinkPreviewResult(url: o["url"] as? String ?? link, site: o["site"] as? String ?? "",
                                           title: o["title"] as? String ?? "", description: o["description"] as? String ?? "")
            job.found(result)
            guard let image = (o["image"] as? String).flatMap(URL.init(string:)), image.scheme == "https" || image.scheme == "http" else {
                job.finish()
                return
            }
            Fetch.get(image, limit: 4 * 1024 * 1024) { picture, _ in
                job.picture(picture.isEmpty ? nil : thumbnail(picture))
            }
        }
    }

    /// The preview's picture: within 400 x 225, a JPEG of at most 48 KB.
    static func thumbnail(_ data: Data) -> Data? {
        guard let image = UIImage(others: data), image.size.width > 0, image.size.height > 0 else { return nil }
        var scale = min(1, min(400 / image.size.width, 225 / image.size.height))
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        while true {
            let size = CGSize(width: max(1, (image.size.width * scale).rounded()), height: max(1, (image.size.height * scale).rounded()))
            let drawn = UIGraphicsImageRenderer(size: size, format: format).image { _ in image.draw(in: CGRect(origin: .zero, size: size)) }
            var quality: CGFloat = 0.8
            while quality >= 0.4 - 0.001 {
                if let jpeg = drawn.jpegData(compressionQuality: quality), jpeg.count <= 48 * 1024 { return jpeg }
                quality -= 0.1
            }
            if size.width <= 40 || size.height <= 24 { return nil }
            scale *= 0.75
        }
    }

    /// One preview being made: what is found so far, handed on once (on the main thread).
    private final class Job {
        private let lock = NSLock()
        private var done: ((LinkPreviewResult?) -> Void)?
        private var result: LinkPreviewResult?

        init(_ done: @escaping (LinkPreviewResult?) -> Void) { self.done = done }

        func found(_ r: LinkPreviewResult) {
            lock.lock()
            result = r
            lock.unlock()
        }

        func picture(_ jpeg: Data?) {
            lock.lock()
            result?.jpeg = jpeg
            lock.unlock()
            finish()
        }

        /// What was found so far (out of time: without the picture still on its way).
        func finish() {
            lock.lock()
            let d = done
            done = nil
            let r = result
            lock.unlock()
            guard let d else { return }
            DispatchQueue.main.async { d(r) }
        }
    }

    /// One GET for a preview: no cookies, at most `limit` bytes, at most five redirects, five seconds.
    private final class Fetch: NSObject, URLSessionDataDelegate {
        private let limit: Int
        private var data = Data()
        private var type = ""
        private var redirects = 0
        private var then: ((Data, String) -> Void)?

        private init(limit: Int, then: @escaping (Data, String) -> Void) {
            self.limit = limit
            self.then = then
        }

        static func get(_ url: URL, limit: Int, then: @escaping (Data, String) -> Void) {
            let config = URLSessionConfiguration.ephemeral
            config.httpCookieAcceptPolicy = .never
            config.httpShouldSetCookies = false
            config.httpCookieStorage = nil
            config.urlCache = nil
            config.timeoutIntervalForRequest = 5
            config.timeoutIntervalForResource = 5
            let fetch = Fetch(limit: limit, then: then)
            let session = URLSession(configuration: config, delegate: fetch, delegateQueue: nil)
            var request = URLRequest(url: url, timeoutInterval: 5)
            request.setValue("Mozilla/5.0 (compatible; ControlTogether link preview)", forHTTPHeaderField: "User-Agent")
            request.setValue("en, *;q=0.5", forHTTPHeaderField: "Accept-Language")
            session.dataTask(with: request).resume()
        }

        func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive response: URLResponse,
                        completionHandler: @escaping (URLSession.ResponseDisposition) -> Void) {
            if let http = response as? HTTPURLResponse {
                type = (http.value(forHTTPHeaderField: "Content-Type") ?? "").lowercased()
                if !(200..<300).contains(http.statusCode) {
                    completionHandler(.cancel)
                    return
                }
            }
            completionHandler(.allow)
        }

        func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive more: Data) {
            data.append(more.prefix(max(0, limit - data.count)))
            if data.count >= limit { dataTask.cancel() } // enough of it
        }

        func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                        newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
            redirects += 1
            let web = request.url?.scheme == "https" || request.url?.scheme == "http"
            completionHandler(redirects <= 5 && web ? request : nil)
        }

        func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
            let enough = data.count >= limit
            let body = error == nil || enough ? data : Data()
            let t = then
            then = nil
            session.finishTasksAndInvalidate()
            t?(body, type)
        }
    }
}

/// The chat's field: :shortcode: suggestions above it while one is typed, and Send.
struct ChatComposer: View {
    @Binding var text: String
    var prompt = "Write something"
    /// Smaller, for the sharing panel.
    var compact = false
    let send: () -> Void

    var body: some View {
        let hint = LinkPreview.suggestions(text)
        VStack(alignment: .leading, spacing: 8) {
            if !hint.codes.isEmpty {
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 6) {
                        ForEach(hint.codes, id: \.self) { c in
                            Button { text = LinkPreview.choose(text, query: hint.query, emoji: c.emoji) } label: {
                                HStack(spacing: 5) {
                                    Text(c.emoji).font(.system(size: compact ? 16 : 18))
                                    Text(c.code).font(Ct.font(compact ? 12 : 13, .semibold)).foregroundColor(Ct.textSoft)
                                }
                                .padding(.horizontal, 10).padding(.vertical, 6)
                                .background(Capsule().fill(Ct.raised))
                                .overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }
                .transition(.opacity)
            }
            HStack(spacing: 8) {
                TextField("", text: $text, prompt: Text(prompt).foregroundColor(Ct.textDim))
                    .font(Ct.font(compact ? 14 : 15)).foregroundColor(Ct.text)
                    .submitLabel(.send).onSubmit(send)
                    .padding(compact ? 10 : 12)
                    .background(RoundedRectangle(cornerRadius: compact ? 10 : 12).fill(Ct.field))
                    .overlay(RoundedRectangle(cornerRadius: compact ? 10 : 12).stroke(Ct.lineStrong, lineWidth: 1))
                    .onChange(of: text) { v in if v.count > 400 { text = String(v.prefix(400)) } }
                Button("Send", action: send).buttonStyle(CtButtonStyle())
                    .disabled(text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
            }
        }
        .animation(.easeOut(duration: 0.15), value: hint.codes.isEmpty)
    }
}

/// A link's preview in a message: its picture (by hash, from `pictures`), the site, the title, the description.
struct EmbedCard: View {
    let embed: Embed
    let pictures: [String: Data]
    var compact = false
    @Environment(\.openURL) private var openURL

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            if let data = pictures[embed.image], let image = UIImage(others: data) {
                Image(uiImage: image).resizable().scaledToFill().frame(maxWidth: compact ? 260 : .infinity)
                    .frame(height: compact ? 90 : 120).clipped().cornerRadius(8)
            }
            if !embed.site.isEmpty { Text(embed.site).font(Ct.font(12)).foregroundColor(Ct.headingSoft) }
            if !embed.title.isEmpty { Text(embed.title).font(Ct.font(14, .semibold)).foregroundColor(Ct.text).lineLimit(2) }
            if !embed.description.isEmpty { Text(embed.description).font(Ct.font(12)).foregroundColor(Ct.textSoft).lineLimit(compact ? 2 : 3) }
        }
        .padding(8)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.black.opacity(0.25)))
        .contentShape(Rectangle())
        .onTapGesture { if let url = URL(string: embed.url), url.scheme == "https" || url.scheme == "http" { openURL(url) } }
    }
}
