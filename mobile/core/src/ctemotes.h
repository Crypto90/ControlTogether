// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Emotes in the phone and TV apps (ctmobile.h, ct_emote_pad): the controller's wheel while Create
// (Share, View) is held, as the desktop app (StreamSession::EmoteCombo) and the page
// (web/js/controllers.js EmoteCombo) have it. One for a session, one for a host.

#ifndef CT_EMOTES_H
#define CT_EMOTES_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ctemotes {

/** Held this long, the wheel shows; let go without an emote, Create reaches the game as a press this long. */
constexpr uint64_t kWheelAfterMs = 220;
constexpr uint64_t kCreateTapMs = 90;

struct Combo
{
	bool held = false;
	bool used = false;
	bool pressed_once = false;
	uint32_t before = 0;
	uint32_t seen = 0;
	uint64_t since = 0;
	int lit = -1;
	uint64_t lit_at = 0;
	std::string pack;
	uint64_t tap_until = 0;
	/** The right stick was pressed meanwhile: a clip, please (taken back by who saves it). */
	bool keep = false;
	/** What the wheel last said (JSON), so that only changes are told. */
	std::string told;

	/**
	 * Before the pad goes on: changes `buttons` in place. `send` sends an emote (false when it did not go),
	 * `chosen` gets the pack chosen with L1/R1.
	 */
	void Apply(uint32_t &buttons, uint64_t now_ms, bool active, const std::vector<std::string> &packs, const std::string &pack_now,
		const std::function<bool(const std::string &, int)> &send, std::string *chosen);
	/** {"wheel":{"shown","pack","lit","litAgo","more"}} */
	std::string WheelJson(uint64_t now_ms, size_t packs) const;
};

/** "free,neon" -> {"free", "neon"}. */
std::vector<std::string> Packs(const char *csv);

} // namespace ctemotes

#endif
