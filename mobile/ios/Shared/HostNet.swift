// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a host on this device needs of the network, in the app and in the broadcast extension: the
// meeting point's and the room list's requests (ct_callbacks.http_post), and this device's own
// address on its Wi-Fi.

import CTCore
import Foundation

enum HostNet {
    /// ct_callbacks.http_post: one POST, waited for (the core asks on threads of its own).
    static let post: @convention(c) (UnsafeMutableRawPointer?, UnsafeMutableRawPointer?, UnsafePointer<CChar>?, UnsafePointer<CChar>?, UInt32) -> Int32 = { _, answer, url, body, timeout in
        guard let url = url.flatMap({ URL(string: String(cString: $0)) }) else { return 0 }
        var request = URLRequest(url: url, timeoutInterval: TimeInterval(timeout) / 1000)
        request.httpMethod = "POST"
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.httpBody = body.map { Data(String(cString: $0).utf8) }
        let done = DispatchSemaphore(value: 0)
        var status: Int32 = -1
        var payload = Data()
        URLSession.shared.dataTask(with: request) { data, response, _ in
            if let r = response as? HTTPURLResponse {
                status = Int32(r.statusCode)
                payload = (data ?? Data()).prefix(64 * 1024)
            }
            done.signal()
        }.resume()
        done.wait()
        if status < 0 { return 0 }
        payload.withUnsafeBytes { raw in ct_http_answer(answer, status, raw.bindMemory(to: CChar.self).baseAddress, payload.count) }
        return 1
    }

    /// This device's address on its Wi-Fi, for friends at home; the meeting point finds it for the rest.
    static func localAddress() -> String {
        var address = ""
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0, let first = list else { return "" }
        defer { freeifaddrs(list) }
        var p: UnsafeMutablePointer<ifaddrs>? = first
        while let i = p {
            let name = String(cString: i.pointee.ifa_name)
            if let sa = i.pointee.ifa_addr, sa.pointee.sa_family == UInt8(AF_INET), name == "en0" {
                var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
                if getnameinfo(sa, socklen_t(sa.pointee.sa_len), &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST) == 0 {
                    address = String(cString: host)
                }
            }
            p = i.pointee.ifa_next
        }
        return address
    }
}
