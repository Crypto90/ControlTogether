// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The pointer held in place on a Mac; see macmouse.h. Built with ARC.

#include "macmouse.h"

#include <QAbstractNativeEventFilter>
#include <QByteArray>
#include <QCoreApplication>

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <CoreGraphics/CoreGraphics.h>

#include <algorithm>
#include <vector>

namespace
{

/** Sees every event the app gets before Qt does, and takes the mouse's way from those that carry one. */
class MoveFilter : public QAbstractNativeEventFilter
{
	public:
		std::function<void(double, double)> moved;

		bool nativeEventFilter(const QByteArray &type, void *message, qintptr *) override
		{
			if(type != "mac_generic_NSEvent" || !moved)
				return false;
			NSEvent *event = (__bridge NSEvent *)message;
			switch(event.type)
			{
				// With a button held, the mouse "drags" instead of moving
				case NSEventTypeMouseMoved:
				case NSEventTypeLeftMouseDragged:
				case NSEventTypeRightMouseDragged:
				case NSEventTypeOtherMouseDragged:
					if(event.deltaX != 0.0 || event.deltaY != 0.0)
						moved(event.deltaX, event.deltaY);
					break;
				default:
					break;
			}
			// The event goes on as it would have
			return false;
		}
};

MoveFilter *filter = nullptr;

} // namespace

void macmouse::Begin(double screen_x, double screen_y, std::function<void(double dx, double dy)> moved)
{
	if(!filter)
	{
		filter = new MoveFilter;
		QCoreApplication::instance()->installNativeEventFilter(filter);
	}
	filter->moved = std::move(moved);
	CGWarpMouseCursorPosition(CGPointMake(screen_x, screen_y));
	CGAssociateMouseAndMouseCursorPosition(false);
}

void macmouse::End()
{
	if(filter)
	{
		QCoreApplication::instance()->removeNativeEventFilter(filter);
		delete filter;
		filter = nullptr;
	}
	CGAssociateMouseAndMouseCursorPosition(true);
}

// ------------------------------------------------------------------ the Mac's own keys

namespace
{

CFMachPortRef key_tap = nullptr;
CFRunLoopSourceRef key_tap_source = nullptr;
std::function<void(uint16_t, bool)> key_to;
std::vector<uint16_t> keys_taken;

bool TakesKey(uint16_t key, CGEventFlags flags)
{
	const bool cmd = (flags & kCGEventFlagMaskCommand) != 0;
	const bool ctrl = (flags & kCGEventFlagMaskControl) != 0;
	// Tab, Space and ` with Cmd (the app switcher, Spotlight, the app's windows); the arrows with
	// Ctrl (Mission Control and the spaces)
	if(cmd && (key == 0x30 || key == 0x31 || key == 0x32))
		return true;
	return ctrl && key >= 0x7b && key <= 0x7e;
}

CGEventRef KeyTap(CGEventTapProxy, CGEventType type, CGEventRef event, void *)
{
	if(type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput)
	{
		if(key_tap)
			CGEventTapEnable(key_tap, true);
		return event;
	}
	if(!key_to || (type != kCGEventKeyDown && type != kCGEventKeyUp) || !NSApp.isActive)
		return event;
	const uint16_t key = static_cast<uint16_t>(CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode));
	const bool down = type == kCGEventKeyDown;
	auto taken = std::find(keys_taken.begin(), keys_taken.end(), key);
	bool take;
	if(!down)
		take = taken != keys_taken.end();
	else
		take = taken != keys_taken.end() || TakesKey(key, CGEventGetFlags(event));
	if(!take)
		return event;
	const bool repeat = CGEventGetIntegerValueField(event, kCGKeyboardEventAutorepeat) != 0;
	if(down && taken == keys_taken.end())
		keys_taken.push_back(key);
	else if(!down && taken != keys_taken.end())
		keys_taken.erase(taken);
	if(!repeat)
		key_to(key, down);
	return nullptr;
}

} // namespace

bool macmouse::TakeSystemKeys(std::function<void(uint16_t mac_key, bool down)> key)
{
	key_to = std::move(key);
	keys_taken.clear();
	if(key_tap)
		return true;
	// Never asks: without the permission the Mac keeps these keys
	if(!AXIsProcessTrusted())
		return false;
	const CGEventMask mask = CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp);
	key_tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault, mask, KeyTap, nullptr);
	if(!key_tap)
		return false;
	key_tap_source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, key_tap, 0);
	CFRunLoopAddSource(CFRunLoopGetMain(), key_tap_source, kCFRunLoopCommonModes);
	CGEventTapEnable(key_tap, true);
	return true;
}

void macmouse::GiveSystemKeysBack()
{
	key_to = nullptr;
	keys_taken.clear();
	if(key_tap_source)
	{
		CFRunLoopRemoveSource(CFRunLoopGetMain(), key_tap_source, kCFRunLoopCommonModes);
		CFRelease(key_tap_source);
		key_tap_source = nullptr;
	}
	if(key_tap)
	{
		CGEventTapEnable(key_tap, false);
		CFMachPortInvalidate(key_tap);
		CFRelease(key_tap);
		key_tap = nullptr;
	}
}
