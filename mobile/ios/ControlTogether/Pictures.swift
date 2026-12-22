// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pictures that come from somebody else: a player's, a music cover, a webcam's, a link preview's, one
// from the list of rooms. Read for their size before anything decodes them. The core looks at those that
// come from a player as well (coplay/imagecheck.h); this holds wherever they come from.

import ImageIO
import UIKit

extension UIImage {
    /// The picture, its size read before anything decodes it; nil when it is none, or has more than `most` pixels a side.
    convenience init?(others data: Data, most: Int = 4096) {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil),
              let about = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any],
              let width = about[kCGImagePropertyPixelWidth] as? Int, let height = about[kCGImagePropertyPixelHeight] as? Int,
              width > 0, height > 0, width <= most, height <= most else { return nil }
        self.init(data: data)
    }
}
