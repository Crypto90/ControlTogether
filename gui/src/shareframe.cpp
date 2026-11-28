// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "shareframe.h"

#if defined(_WIN32)
#include <windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>

#ifndef WDA_EXCLUDEFROMCAPTURE
// Windows 10 2004: shown on the screen, left out of every capture
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {

// The app's colours: its purple into its cyan (gui/src/qml/controls/Theme.qml, the logo)
const double kFrom[3] = { 167, 123, 255 };
const double kTo[3] = { 0, 242, 255 };
// Fading in, staying, fading out (milliseconds)
const int kFadeIn = 220, kStay = 2600, kFadeOut = 800;
// The line and its glow inward, at 96 dpi
const double kLine = 3.0, kGlow = 16.0;

std::mutex frame_mutex;
std::thread frame_thread;
std::atomic<HWND> frame_window{nullptr};
std::atomic<bool> frame_stop{false};

/** Where the target is on the screen now; false when it is gone or minimised. */
bool TargetRect(const PcSource::Target &target, RECT *rect)
{
	if(target.kind == QLatin1String("screen"))
	{
		MONITORINFO info = {};
		info.cbSize = sizeof(info);
		if(!GetMonitorInfoW(reinterpret_cast<HMONITOR>(static_cast<quintptr>(target.handle)), &info))
			return false;
		*rect = info.rcMonitor;
		return true;
	}
	const HWND window = reinterpret_cast<HWND>(static_cast<quintptr>(target.handle));
	if(!IsWindow(window) || IsIconic(window) || !IsWindowVisible(window))
		return false;
	// The window as it is seen, without its invisible resize border
	if(FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, rect, sizeof(*rect))) && !GetWindowRect(window, rect))
		return false;
	return rect->right > rect->left && rect->bottom > rect->top;
}

/** The frame in a bitmap of the rectangle's size: a line along the edges and a glow inward. */
HBITMAP Paint(HDC dc, int w, int h, double scale)
{
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void *bits = nullptr;
	HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	if(!bitmap || !bits)
		return bitmap;
	auto *px = static_cast<uint32_t *>(bits);
	std::fill(px, px + static_cast<size_t>(w) * h, 0u);
	const double line = std::max(2.0, kLine * scale), glow = std::max(8.0, kGlow * scale);
	const int band = static_cast<int>(std::ceil(glow));
	auto put = [&](int x, int y) {
		const double d = std::min({ x + 0.5, y + 0.5, w - x - 0.5, h - y - 0.5 });
		double a;
		if(d <= line)
			a = 0.95;
		else
		{
			const double t = 1.0 - (d - line) / (glow - line);
			a = t > 0 ? 0.42 * t * t : 0.0;
		}
		if(a <= 0)
			return;
		// Along the frame from top left to bottom right, purple into cyan
		const double k = std::clamp((static_cast<double>(x) / w) * 0.75 + (static_cast<double>(y) / h) * 0.25, 0.0, 1.0);
		const uint32_t alpha = static_cast<uint32_t>(std::lround(a * 255));
		uint32_t c[3];
		for(int i = 0; i < 3; i++)
			c[i] = static_cast<uint32_t>(std::lround((kFrom[i] + (kTo[i] - kFrom[i]) * k) * a)); // premultiplied
		px[static_cast<size_t>(y) * w + x] = (alpha << 24) | (c[0] << 16) | (c[1] << 8) | c[2];
	};
	// Only the bands along the edges: the middle stays clear
	for(int y = 0; y < h; y++)
	{
		if(y < band || y >= h - band)
		{
			for(int x = 0; x < w; x++)
				put(x, y);
		}
		else
		{
			for(int x = 0; x < band && x < w; x++)
				put(x, y);
			for(int x = std::max(band, w - band); x < w; x++)
				put(x, y);
		}
	}
	return bitmap;
}

LRESULT CALLBACK FrameProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	if(message == WM_NCHITTEST)
		return HTTRANSPARENT;
	return DefWindowProcW(window, message, wparam, lparam);
}

void Run(PcSource::Target target, bool keep)
{
	static const wchar_t kClass[] = L"ControlTogetherShareFrame";
	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = FrameProc;
	wc.hInstance = GetModuleHandleW(nullptr);
	wc.lpszClassName = kClass;
	RegisterClassExW(&wc);
	RECT rect;
	if(!TargetRect(target, &rect))
		return;
	HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
		kClass, L"", WS_POPUP, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
		nullptr, nullptr, wc.hInstance, nullptr);
	if(!window)
		return;
	// The others never see it, nor does this app's own capture
	SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE);
	frame_window = window;

	using GetDpiForWindowFn = UINT (WINAPI *)(HWND);
	auto dpi_of = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
	HDC screen = GetDC(nullptr);
	HDC memory = CreateCompatibleDC(screen);
	HBITMAP bitmap = nullptr;
	RECT painted = {};
	const DWORD started = GetTickCount();
	bool shown = false;
	while(!frame_stop)
	{
		MSG msg;
		while(PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
		const DWORD t = GetTickCount() - started;
		double alpha;
		if(t < static_cast<DWORD>(kFadeIn))
			alpha = static_cast<double>(t) / kFadeIn;
		else if(keep || t < static_cast<DWORD>(kFadeIn + kStay))
			alpha = 1.0;
		else if(t < static_cast<DWORD>(kFadeIn + kStay + kFadeOut))
			alpha = 1.0 - static_cast<double>(t - kFadeIn - kStay) / kFadeOut;
		else
			break;
		RECT now;
		const bool there = TargetRect(target, &now);
		if(!there)
		{
			// Minimised or gone: no frame while it is not on the screen
			if(shown)
			{
				ShowWindow(window, SW_HIDE);
				shown = false;
			}
			Sleep(100);
			continue;
		}
		const int w = now.right - now.left, h = now.bottom - now.top;
		if(!bitmap || !EqualRect(&now, &painted))
		{
			if(bitmap)
				DeleteObject(bitmap);
			const double scale = dpi_of ? dpi_of(window) / 96.0 : 1.0;
			bitmap = Paint(screen, w, h, scale);
			painted = now;
		}
		if(bitmap)
		{
			HGDIOBJ old = SelectObject(memory, bitmap);
			POINT at = { now.left, now.top }, zero = { 0, 0 };
			SIZE size = { w, h };
			BLENDFUNCTION blend = { AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(std::clamp(alpha, 0.0, 1.0) * 255)), AC_SRC_ALPHA };
			UpdateLayeredWindow(window, screen, &at, &size, memory, &zero, 0, &blend, ULW_ALPHA);
			SelectObject(memory, old);
			if(!shown)
			{
				ShowWindow(window, SW_SHOWNOACTIVATE);
				shown = true;
			}
		}
		// Smooth while it fades, calm while it stays
		Sleep(alpha < 1.0 ? 16 : 120);
	}
	frame_window = nullptr;
	DestroyWindow(window);
	if(bitmap)
		DeleteObject(bitmap);
	DeleteDC(memory);
	ReleaseDC(nullptr, screen);
}

} // namespace

void ShareFrame::Show(const PcSource::Target &target, bool keep)
{
	if(target.kind != QLatin1String("window") && target.kind != QLatin1String("screen"))
		return;
	Hide();
	std::lock_guard<std::mutex> lock(frame_mutex);
	frame_stop = false;
	frame_thread = std::thread(Run, target, keep);
}

void ShareFrame::Hide()
{
	std::lock_guard<std::mutex> lock(frame_mutex);
	frame_stop = true;
	if(frame_thread.joinable())
		frame_thread.join();
}

#else

void ShareFrame::Show(const PcSource::Target &, bool) {}
void ShareFrame::Hide() {}

#endif
