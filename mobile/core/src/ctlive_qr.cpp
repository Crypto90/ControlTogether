// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A QR code as SVG text, for the stream's scenes and the companion (the desktop's generator, third-party/qrcodegen).

#include "ctlive.h"

#include "qrcodegen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

size_t ct_qr_svg(const char *text, char *out, size_t size)
{
	if(!text || !out || !size)
		return 0;
	using qrcodegen::QrCode;
	std::string svg;
	try
	{
		const QrCode qr = QrCode::encodeText(text, QrCode::Ecc::MEDIUM);
		const int n = qr.getSize();
		const int border = 2;
		std::string path;
		for(int y = 0; y < n; y++)
		{
			for(int x = 0; x < n; x++)
			{
				if(qr.getModule(x, y))
					path += "M" + std::to_string(x + border) + "," + std::to_string(y + border) + "h1v1h-1z";
			}
		}
		const std::string side = std::to_string(n + 2 * border);
		svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + side + " " + side
			+ "\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"#f3f1ff\"/><path fill=\"#15122b\" d=\""
			+ path + "\"/></svg>";
	}
	catch(...)
	{
		return 0;
	}
	if(svg.size() + 1 > size)
		return 0;
	std::memcpy(out, svg.c_str(), svg.size() + 1);
	return svg.size();
}
