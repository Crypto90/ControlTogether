// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Emotes in a session (coplay protocol.h, EmoteUp and Emote): sending ours from the stream menu, the
// keys 1 to 8 and the controller's wheel (Create held, then the D-pad or a face button), and what
// arrives from everybody, for the display on the game picture (StreamHud.qml) and its sound
// (LiveAlerts::OnEmote). What they look like and how they move: web/js/emotemotion.js.

#include <streamsession.h>
#include <controllermanager.h>
#include <settings.h>
#include <supporterlinks.h>
#include <keymouse.h>

#include <coplay/ownership.h>
#include <coplay/protocol.h>

#include <QDateTime>
#include <QKeyEvent>
#include <QTimer>

namespace {

/**
 * The packs and their emotes in their order, as web/js/emotemotion.js has them (test/web/emotes.test.mjs
 * keeps the two alike): the pictures are web/img/emotes/<pack>/<id>.svg, the sounds web/sounds/emotes/<pack>/<id>.mp3.
 */
struct EmotePack
{
	const char *id;
	const char *emotes[8];
};
const EmotePack kEmotePacks[] = {
	{ "free", { "gg", "laugh", "fire", "heart", "wow", "thumbs", "clap", "shock" } },
	{ "neon", { "crown", "skull", "popcorn", "salt", "bolt", "snail", "rage", "party" } },
	{ "pixel", { "heart", "coin", "trophy", "skull", "star", "potion", "sword", "ghost" } },
	{ "comic", { "pow", "boom", "yes", "nooo", "oof", "lol", "omg", "nice" } },
	{ "critters", { "cat", "dog", "frog", "panda", "bunny", "fox", "penguin", "hamster" } },
	{ "space", { "rocket", "ufo", "alien", "planet", "blackhole", "astronaut", "meteor", "shooting" } },
	{ "snacks", { "pizza", "donut", "coffee", "taco", "chili", "icecream", "cookie", "cake" } },
	{ "quest", { "nat20", "nat1", "chest", "dragon", "shield", "wand", "scroll", "levelup" } },
	{ "kindred", { "highfive", "squad", "backup", "match", "hug", "playertwo", "bff", "cheers" } },
};

/** The id of a pack's emote ("fire"), or "" for one this version does not know. */
QString EmoteId(const std::string &pack, uint8_t index)
{
	for(const EmotePack &p : kEmotePacks)
	{
		if(pack == p.id && index < 8)
			return QString::fromLatin1(p.emotes[index]);
	}
	return QString();
}

constexpr uint32_t kDpad[4] = { CHIAKI_CONTROLLER_BUTTON_DPAD_UP, CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT,
	CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN, CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT };
/** Triangle, Circle, Cross, Square: the face buttons where the D-pad's directions are (Y, B, A, X). */
constexpr uint32_t kFace[4] = { CHIAKI_CONTROLLER_BUTTON_PYRAMID, CHIAKI_CONTROLLER_BUTTON_MOON,
	CHIAKI_CONTROLLER_BUTTON_CROSS, CHIAKI_CONTROLLER_BUTTON_BOX };
constexpr uint32_t kWheelButtons = CHIAKI_CONTROLLER_BUTTON_DPAD_UP | CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT
	| CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN | CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT | CHIAKI_CONTROLLER_BUTTON_PYRAMID
	| CHIAKI_CONTROLLER_BUTTON_MOON | CHIAKI_CONTROLLER_BUTTON_CROSS | CHIAKI_CONTROLLER_BUTTON_BOX
	| CHIAKI_CONTROLLER_BUTTON_L1 | CHIAKI_CONTROLLER_BUTTON_R1;
/** Held this long, the wheel shows (a quicker emote shows it as it goes). */
constexpr int kWheelAfterMs = 220;
/** Let go without an emote: Create reaches the game as a press this long. */
constexpr qint64 kCreateTapMs = 90;

} // namespace

bool StreamSession::coplayEmoteSupporter() const
{
	if(!app_settings || !supporter::Valid(app_settings->GetSupporterKey()))
		return false;
	// A guest proves it to the host with the looks server's proof; the host knows it of itself
	return IsCoPlayHosting()
		|| !supporter::ProofFor(app_settings, QStringLiteral("supporter"), QString::fromLatin1(coplay::kSupporterProofId)).isEmpty();
}

QStringList StreamSession::coplayEmotePacks() const
{
	QStringList packs;
	const bool all = coplayEmoteSupporter();
	const QStringList proven = app_settings ? supporter::Proven(app_settings, QStringLiteral("emote")) : QStringList();
	for(const EmotePack &pack : kEmotePacks)
	{
		const QString id = QString::fromLatin1(pack.id);
		// A supporter has every pack but an earned one (Kindred), which needs its proof like anybody's
		if(id == QLatin1String(coplay::kFreeEmotePack) || (all && !coplay::EmotePackEarned(pack.id)) || proven.contains(id))
			packs.append(id);
	}
	return packs;
}

QString StreamSession::EmotePackNow() const
{
	const QStringList packs = coplayEmotePacks();
	const QString chosen = app_settings ? app_settings->GetCoPlayEmotePack() : QString();
	return packs.contains(chosen) ? chosen : QString::fromLatin1(coplay::kFreeEmotePack);
}

bool StreamSession::coplaySendEmote(const QString &pack, int index)
{
	if(!IsCoPlayActive() || index < 0 || index >= coplay::kEmotesPerPack || !coplayEmotePacks().contains(pack))
		return false;
	// A pack bought or earned: its proof, which the guest's connection signs for this session (a supporter needs
	// none, but for an earned pack)
	std::string proof;
	if(pack != QLatin1String(coplay::kFreeEmotePack) && app_settings && !IsCoPlayHosting())
		proof = supporter::ProofFor(app_settings, QStringLiteral("emote"), pack).toStdString();
	return CoPlaySendEmoteToRoom(pack.toStdString(), static_cast<uint8_t>(index), proof);
}

void StreamSession::CoPlayOnEmote(const coplay::Emote &e)
{
	// A pack of a later version: nothing to draw it with here
	const QString id = EmoteId(e.pack, e.index);
	if(id.isEmpty())
		return;
	QVariantMap emote;
	emote.insert(QStringLiteral("emote"), id);
	emote.insert(QStringLiteral("slot"), e.slot);
	emote.insert(QStringLiteral("id"), e.id);
	emote.insert(QStringLiteral("pack"), QString::fromStdString(e.pack));
	emote.insert(QStringLiteral("index"), e.index);
	emote.insert(QStringLiteral("mine"), static_cast<int>(e.slot) == CoPlayOwnSlot());
	emit coplayEmote(emote);
}

bool StreamSession::EmoteKey(QKeyEvent *event)
{
	if(event->type() != QEvent::KeyPress || !IsCoPlayActive())
		return false;
	const int key = event->key();
	if(key < Qt::Key_1 || key > Qt::Key_8)
		return false;
	const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
	if(mods != Qt::NoModifier)
		return false;
	// A key the keyboard plays with (keyboard and mouse as a controller) stays the game's
	if(keyboard_controller_enabled && key_mouse && key_mouse->Binds(key))
		return false;
	if(!event->isAutoRepeat())
		coplaySendEmote(EmotePackNow(), key - Qt::Key_1);
	return true;
}

void StreamSession::EmoteWheelUpdate()
{
	QVariantMap w;
	w.insert(QStringLiteral("shown"), emote_hold.held && emote_hold.shown);
	w.insert(QStringLiteral("pack"), emote_hold.pack.isEmpty() ? EmotePackNow() : emote_hold.pack);
	w.insert(QStringLiteral("lit"), emote_hold.lit);
	w.insert(QStringLiteral("litAt"), emote_hold.lit_at);
	// What the button held is called on this controller, and the face buttons' symbols
	QString hold = QStringLiteral("View");
	QString kind = QStringLiteral("xbox");
	for(Controller *c : controllers)
	{
		if(!c || !c->IsConnected())
			continue;
		if(c->IsPS())
		{
			hold = c->IsDualSense() ? QStringLiteral("Create") : QStringLiteral("Share");
			kind = QStringLiteral("ps");
		}
		break;
	}
	w.insert(QStringLiteral("holdName"), hold);
	w.insert(QStringLiteral("padKind"), kind);
	if(w != emote_wheel)
	{
		emote_wheel = w;
		emit coplayEmoteWheelChanged();
	}
}

void StreamSession::EmoteCombo(ChiakiControllerState *state)
{
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	const bool on = IsCoPlayActive() && app_settings && app_settings->GetCoPlayEmoteCombo();
	const bool create = (state->buttons & CHIAKI_CONTROLLER_BUTTON_SHARE) != 0;
	if(!emote_hold_timer)
	{
		emote_hold_timer = new QTimer(this);
		emote_hold_timer->setSingleShot(true);
		connect(emote_hold_timer, &QTimer::timeout, this, [this]() {
			if(emote_hold.held && !emote_hold.shown)
			{
				emote_hold.shown = true;
				EmoteWheelUpdate();
			}
			// The press of Create for the game ends on time, also without anything else pressed
			if(emote_hold.tap_until)
				SendFeedbackState();
		});
	}

	if(on && create && !emote_hold.held)
	{
		emote_hold = EmoteHold();
		emote_hold.held = true;
		emote_hold.since = now;
		emote_hold.before = state->buttons & ~CHIAKI_CONTROLLER_BUTTON_SHARE;
		emote_hold.pack = EmotePackNow();
		emote_hold_timer->start(kWheelAfterMs);
	}

	if(emote_hold.held)
	{
		if(create && on)
		{
			state->buttons &= ~CHIAKI_CONTROLLER_BUTTON_SHARE;
			// What was down before goes on to the game; what goes down now is the wheel's
			emote_hold.before &= state->buttons;
			const uint32_t fresh = state->buttons & kWheelButtons & ~emote_hold.before;
			const uint32_t pressed = fresh & ~emote_hold.seen;
			emote_hold.seen = fresh;
			state->buttons &= ~fresh;
			if(pressed)
			{
				emote_hold.shown = true;
				const QStringList packs = coplayEmotePacks();
				if(pressed & (CHIAKI_CONTROLLER_BUTTON_L1 | CHIAKI_CONTROLLER_BUTTON_R1))
				{
					int at = std::max<int>(0, static_cast<int>(packs.indexOf(emote_hold.pack)));
					at = (at + ((pressed & CHIAKI_CONTROLLER_BUTTON_R1) ? 1 : static_cast<int>(packs.size()) - 1)) % static_cast<int>(packs.size());
					emote_hold.pack = packs.value(at, QString::fromLatin1(coplay::kFreeEmotePack));
					if(app_settings)
						app_settings->SetCoPlayEmotePack(emote_hold.pack);
					emote_hold.used = true;
					emote_hold.lit = -1;
				}
				for(int i = 0; i < 8; i++)
				{
					if(pressed & (i < 4 ? kDpad[i] : kFace[i - 4]))
					{
						emote_hold.used = true;
						if(coplaySendEmote(emote_hold.pack, i))
						{
							emote_hold.lit = i;
							emote_hold.lit_at = now;
						}
						break;
					}
				}
			}
		}
		else
		{
			// Let go (or switched off): a hold that sent nothing gives the game its press of Create
			const bool tap = on && !emote_hold.used;
			emote_hold.held = false;
			emote_hold.shown = false;
			emote_hold_timer->stop();
			if(tap)
			{
				emote_hold.tap_until = now + kCreateTapMs;
				emote_hold_timer->start(static_cast<int>(kCreateTapMs) + 5);
			}
		}
		EmoteWheelUpdate();
	}

	if(emote_hold.tap_until)
	{
		if(now < emote_hold.tap_until)
			state->buttons |= CHIAKI_CONTROLLER_BUTTON_SHARE;
		else
			emote_hold.tap_until = 0;
	}
}
