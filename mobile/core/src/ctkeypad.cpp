// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The keyboard and the mouse as a controller for the phone, tablet and TV apps (ctmobile.h,
// "keyboard and mouse"): the desktop app's own converter (gui/src/keymousepad.cpp, plain C++), with
// its "shooter" layout, keys named by their USB HID usage (what iOS's GCKeyCode is, and what the
// Android app maps its key codes to).

#include "ctmobile.h"

#include "keymousepad.h"

#include <cstring>

using keymouse::Function;

namespace {

void Bind(keymouse::Bindings &b, Function f, uint32_t code)
{
	keymouse::Input i;
	i.code = code;
	b[static_cast<size_t>(f)].push_back(i);
}

/** As the desktop app's ShooterLayout (gui/src/keymouse.cpp), by HID usage. */
keymouse::Bindings Shooter()
{
	keymouse::Bindings b;
	Bind(b, Function::LeftUp, 0x1A);    // W
	Bind(b, Function::LeftLeft, 0x04);  // A
	Bind(b, Function::LeftDown, 0x16);  // S
	Bind(b, Function::LeftRight, 0x07); // D
	Bind(b, Function::R2, keymouse::kMouseButton + 1);
	Bind(b, Function::L2, keymouse::kMouseButton + 2);
	Bind(b, Function::Cross, 0x2C);     // Space
	Bind(b, Function::Circle, 0x06);    // C
	Bind(b, Function::Circle, 0xE0);    // left Control
	Bind(b, Function::Square, 0x15);    // R
	Bind(b, Function::Square, 0x08);    // E
	Bind(b, Function::Triangle, 0x1E);  // 1
	Bind(b, Function::Triangle, keymouse::kWheelUp);
	Bind(b, Function::Triangle, keymouse::kWheelDown);
	Bind(b, Function::L1, 0x14);        // Q
	Bind(b, Function::L1, keymouse::kMouseButton + 4);
	Bind(b, Function::R1, 0x0A);        // G
	Bind(b, Function::R1, keymouse::kMouseButton + 5);
	Bind(b, Function::L3, 0xE1);        // left Shift
	Bind(b, Function::R3, 0x09);        // F
	Bind(b, Function::R3, keymouse::kMouseButton + 3);
	Bind(b, Function::DpadUp, 0x52);
	Bind(b, Function::DpadDown, 0x51);
	Bind(b, Function::DpadLeft, 0x50);
	Bind(b, Function::DpadRight, 0x4F);
	Bind(b, Function::Options, 0x29);   // Escape
	Bind(b, Function::Touchpad, 0x2B);  // Tab
	Bind(b, Function::Touchpad, 0x10);  // M
	Bind(b, Function::Ps, 0x3A);        // F1
	Bind(b, Function::Create, 0x3B);    // F2
	Bind(b, Function::Walk, 0xE2);      // left Alt
	Bind(b, Function::MouseCatch, 0x41); // F8
	return b;
}

} // namespace

struct ct_keypad
{
	keymouse::Converter converter;
};

extern "C" {

ct_keypad *ct_keypad_new(void)
{
	auto *k = new ct_keypad;
	k->converter.SetBindings(Shooter());
	keymouse::Options o;
	o.aim = true; // the mouse aims, as in a game on a computer
	k->converter.SetOptions(o);
	return k;
}

void ct_keypad_free(ct_keypad *k)
{
	delete k;
}

int ct_keypad_press(ct_keypad *k, uint32_t input, int down)
{
	if(!k)
		return CT_KEYPAD_NOTHING;
	const Function f = k->converter.Press(input, 0, down != 0);
	if(f == Function::Count)
		return CT_KEYPAD_NOTHING;
	if(f == Function::MouseCatch)
		return down ? CT_KEYPAD_CATCH : CT_KEYPAD_BOUND;
	return CT_KEYPAD_BOUND;
}

void ct_keypad_wheel(ct_keypad *k, int notches, uint64_t now_ms)
{
	if(k)
		k->converter.Wheel(notches, now_ms);
}

void ct_keypad_move(ct_keypad *k, double dx, double dy, uint64_t now_ms)
{
	if(k)
		k->converter.Move(dx, dy, now_ms);
}

void ct_keypad_aim(ct_keypad *k, int on)
{
	if(!k)
		return;
	keymouse::Options o = k->converter.GetOptions();
	o.aim = on != 0;
	k->converter.SetOptions(o);
}

void ct_keypad_release_all(ct_keypad *k)
{
	if(k)
		k->converter.ReleaseAll();
}

int ct_keypad_state(ct_keypad *k, uint64_t now_ms, ct_pad *pad)
{
	if(!k || !pad)
		return 0;
	const keymouse::Pad p = k->converter.State(now_ms);
	pad->buttons = p.buttons; // the stream library's bits, the same as CT_BUTTON_*
	pad->l2 = p.l2;
	pad->r2 = p.r2;
	pad->left_x = p.left_x;
	pad->left_y = p.left_y;
	pad->right_x = p.right_x;
	pad->right_y = p.right_y;
	return k->converter.Busy(now_ms) ? 1 : 0;
}

} // extern "C"
