// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Keys from the system (gui/src/globalhotkey.cpp): two of them side by side, and each hears only its own. The
// system's word is made up here (nothing is pressed); the keys taken for a moment are ones no keyboard has.
//
//   build/gui/globalhotkey-test

#include "globalhotkey.h"

#include <QCoreApplication>
#include <QElapsedTimer>

#include <cstdio>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <Carbon/Carbon.h>
#endif

static int checks = 0, failed = 0;
#define CHECK(x) do { checks++; if(!(x)) { failed++; std::printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); } } while(0)

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
/** What the system says when the key with this number is pressed. */
static void Press(int id)
{
#if defined(Q_OS_WIN)
	PostThreadMessageW(GetCurrentThreadId(), WM_HOTKEY, static_cast<WPARAM>(id), 0);
#else
	EventRef event = nullptr;
	CreateEvent(nullptr, kEventClassKeyboard, kEventHotKeyPressed, GetCurrentEventTime(), kEventAttributeNone, &event);
	const EventHotKeyID hot = { 'PSRS', static_cast<UInt32>(id) };
	SetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, sizeof(hot), &hot);
	SendEventToEventTarget(event, GetApplicationEventTarget());
	ReleaseEvent(event);
#endif
	QElapsedTimer t;
	for(t.start(); t.elapsed() < 60;)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}
#endif

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	GlobalHotkey stats, clip;
	int of_stats = 0, of_clip = 0;
	QObject::connect(&stats, &GlobalHotkey::pressed, [&]() { of_stats++; });
	QObject::connect(&clip, &GlobalHotkey::pressed, [&]() { of_clip++; });
	CHECK(stats.Set(QString()) && clip.Set(QString()) && clip.Key().isEmpty());
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
	CHECK(GlobalHotkey::Supported());
	CHECK(stats.Set(QStringLiteral("Ctrl+Alt+Shift+F18")) && clip.Set(QStringLiteral("F19")));
	CHECK(clip.Key() == QStringLiteral("F19"));
	// Their numbers, in the order they were made
	Press(0x5053);
	CHECK(of_stats == 1 && of_clip == 0);
	Press(0x5054);
	CHECK(of_stats == 1 && of_clip == 1);
	Press(0x5055); // nobody's
	CHECK(of_stats == 1 && of_clip == 1);
	// What cannot be taken, and letting go
	CHECK(!clip.Set(QStringLiteral("Ctrl+Space")) && clip.Key().isEmpty());
	CHECK(clip.Set(QStringLiteral("Ctrl+F20")) && clip.Set(QString()) && clip.Key().isEmpty());
#else
	CHECK(!GlobalHotkey::Supported() && !clip.Set(QStringLiteral("F19")) && clip.Key().isEmpty());
#endif
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
