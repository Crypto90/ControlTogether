// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A key the system hands to the app while another program is in front (globalhotkey.h).

#include "globalhotkey.h"

#include <QCoreApplication>
#include <QKeySequence>
#include <QMetaObject>

#if defined(Q_OS_WIN)
#include <QAbstractNativeEventFilter>
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <Carbon/Carbon.h>
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
namespace {

/** The key and the modifiers of a key's portable text; false for what cannot be taken. */
bool ParseKey(const QString &text, int &key, Qt::KeyboardModifiers &mods)
{
	const QKeySequence sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
	if(sequence.isEmpty())
		return false;
	key = sequence[0].key();
	mods = sequence[0].keyboardModifiers();
	return (key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9)
		|| (key >= Qt::Key_F1 && key <= Qt::Key_F24);
}

/** Each key the app takes has a number of its own: the system's word comes with it. */
int NextId()
{
	static int last = 0x5052; // "PS" and on
	return ++last;
}

} // namespace
#endif

#if defined(Q_OS_WIN)

namespace {

class HotkeyFilter : public QAbstractNativeEventFilter
{
	public:
		explicit HotkeyFilter(GlobalHotkey *owner) : id(NextId()), owner(owner) {}

		const int id;

		bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override
		{
			// Registered without a window: WM_HOTKEY comes to the thread's queue, which Qt's event
			// dispatcher shows its filters too
			const MSG *msg = static_cast<const MSG *>(message);
			if(msg && msg->message == WM_HOTKEY && msg->wParam == static_cast<WPARAM>(id))
			{
				QMetaObject::invokeMethod(owner, &GlobalHotkey::pressed, Qt::QueuedConnection);
				return true;
			}
			return false;
		}

	private:
		GlobalHotkey *owner;
};

} // namespace

struct GlobalHotkey::Private
{
	HotkeyFilter filter;
	bool registered = false;
	explicit Private(GlobalHotkey *owner) : filter(owner) {}
};

bool GlobalHotkey::Supported()
{
	return true;
}

GlobalHotkey::GlobalHotkey(QObject *parent) : QObject(parent), d(new Private(this))
{
	QCoreApplication::instance()->installNativeEventFilter(&d->filter);
}

GlobalHotkey::~GlobalHotkey()
{
	Release();
	if(QCoreApplication::instance())
		QCoreApplication::instance()->removeNativeEventFilter(&d->filter);
	delete d;
}

void GlobalHotkey::Release()
{
	if(d->registered)
		UnregisterHotKey(nullptr, d->filter.id);
	d->registered = false;
	key.clear();
}

bool GlobalHotkey::Set(const QString &text)
{
	if(text == key && (d->registered || text.isEmpty()))
		return true;
	Release();
	int k = 0;
	Qt::KeyboardModifiers mods;
	if(text.isEmpty() || !ParseKey(text, k, mods))
		return text.isEmpty();
	// Letters and digits are their own virtual keys ('A', '0'), the F keys from VK_F1 on
	const UINT vk = k >= Qt::Key_F1 && k <= Qt::Key_F24 ? static_cast<UINT>(VK_F1 + (k - Qt::Key_F1)) : static_cast<UINT>(k);
	UINT modifiers = MOD_NOREPEAT;
	if(mods & Qt::ControlModifier)
		modifiers |= MOD_CONTROL;
	if(mods & Qt::ShiftModifier)
		modifiers |= MOD_SHIFT;
	if(mods & Qt::AltModifier)
		modifiers |= MOD_ALT;
	if(mods & Qt::MetaModifier)
		modifiers |= MOD_WIN;
	if(!RegisterHotKey(nullptr, d->filter.id, modifiers, vk))
		return false;
	d->registered = true;
	key = text;
	return true;
}

#elif defined(Q_OS_MACOS)

namespace {

constexpr OSType kHotkeySignature = 'PSRS';

/** A Mac's key codes (the keyboard's places, kVK_ANSI_*) for the keys that can be taken. */
bool MacKeyCode(int key, UInt32 &code)
{
	static const UInt32 letters[26] = { kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F,
		kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L, kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O,
		kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R, kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X,
		kVK_ANSI_Y, kVK_ANSI_Z };
	static const UInt32 digits[10] = { kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4, kVK_ANSI_5,
		kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9 };
	static const UInt32 functions[20] = { kVK_F1, kVK_F2, kVK_F3, kVK_F4, kVK_F5, kVK_F6, kVK_F7, kVK_F8, kVK_F9, kVK_F10,
		kVK_F11, kVK_F12, kVK_F13, kVK_F14, kVK_F15, kVK_F16, kVK_F17, kVK_F18, kVK_F19, kVK_F20 };
	if(key >= Qt::Key_A && key <= Qt::Key_Z)
		code = letters[key - Qt::Key_A];
	else if(key >= Qt::Key_0 && key <= Qt::Key_9)
		code = digits[key - Qt::Key_0];
	else if(key >= Qt::Key_F1 && key <= Qt::Key_F20)
		code = functions[key - Qt::Key_F1];
	else
		return false;
	return true;
}

struct HotkeyOwner
{
	GlobalHotkey *owner;
	UInt32 id;
};

OSStatus HotkeyHandler(EventHandlerCallRef, EventRef event, void *user)
{
	const HotkeyOwner *of = static_cast<const HotkeyOwner *>(user);
	EventHotKeyID id{};
	if(GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(id), nullptr, &id) != noErr
			|| id.signature != kHotkeySignature || id.id != of->id)
		return eventNotHandledErr; // another one's: its handler is asked next
	QMetaObject::invokeMethod(of->owner, &GlobalHotkey::pressed, Qt::QueuedConnection);
	return noErr;
}

} // namespace

struct GlobalHotkey::Private
{
	EventHandlerRef handler = nullptr;
	EventHotKeyRef ref = nullptr;
	HotkeyOwner of;
	explicit Private(GlobalHotkey *owner) : of{ owner, static_cast<UInt32>(NextId()) } {}
};

bool GlobalHotkey::Supported()
{
	return true;
}

GlobalHotkey::GlobalHotkey(QObject *parent) : QObject(parent), d(new Private(this))
{
	const EventTypeSpec type = { kEventClassKeyboard, kEventHotKeyPressed };
	InstallApplicationEventHandler(&HotkeyHandler, 1, &type, &d->of, &d->handler);
}

GlobalHotkey::~GlobalHotkey()
{
	Release();
	if(d->handler)
		RemoveEventHandler(d->handler);
	delete d;
}

void GlobalHotkey::Release()
{
	if(d->ref)
		UnregisterEventHotKey(d->ref);
	d->ref = nullptr;
	key.clear();
}

bool GlobalHotkey::Set(const QString &text)
{
	if(text == key && (d->ref || text.isEmpty()))
		return true;
	Release();
	int k = 0;
	Qt::KeyboardModifiers mods;
	UInt32 code = 0;
	if(text.isEmpty() || !ParseKey(text, k, mods) || !MacKeyCode(k, code) || !d->handler)
		return text.isEmpty();
	// Qt's Ctrl is the Command key on a Mac, its Meta the Control key
	UInt32 modifiers = 0;
	if(mods & Qt::ControlModifier)
		modifiers |= cmdKey;
	if(mods & Qt::MetaModifier)
		modifiers |= controlKey;
	if(mods & Qt::ShiftModifier)
		modifiers |= shiftKey;
	if(mods & Qt::AltModifier)
		modifiers |= optionKey;
	const EventHotKeyID id = { kHotkeySignature, d->of.id };
	if(RegisterEventHotKey(code, modifiers, id, GetApplicationEventTarget(), 0, &d->ref) != noErr)
	{
		d->ref = nullptr;
		return false;
	}
	key = text;
	return true;
}

#else

// Linux and the rest: no key while another program is in front (X11 could, Wayland cannot); the
// window's own key stays
struct GlobalHotkey::Private
{
};

bool GlobalHotkey::Supported()
{
	return false;
}

GlobalHotkey::GlobalHotkey(QObject *parent) : QObject(parent), d(new Private)
{
}

GlobalHotkey::~GlobalHotkey()
{
	delete d;
}

void GlobalHotkey::Release()
{
	key.clear();
}

bool GlobalHotkey::Set(const QString &text)
{
	key.clear();
	return text.isEmpty();
}

#endif
