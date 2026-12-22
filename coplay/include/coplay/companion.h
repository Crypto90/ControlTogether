// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_COMPANION_H
#define COPLAY_COMPANION_H

/*
 * The companion: a phone, a tablet or a second window that shows what this app does and works its
 * switches (docs/companion.md). It is a page in a browser and gets here the way a browser guest
 * does (web.h): sealed notes at the meeting point, then a direct, encrypted WebRTC connection. It
 * is no guest, though: it has a room of its own there, with a key of its own that no invite
 * carries, and it works with no session running.
 *
 * Who gets in:
 *   - the link in the QR code carries the key and a pairing code. The code works once and for ten
 *     minutes, so a picture of the QR code is worth nothing afterwards;
 *   - a device with a right code waits until somebody at this app says what it may do;
 *   - from then on it has a token of its own and comes in by itself, until it is forgotten here.
 *
 * On the data channel, which the page opens ordered and reliable, a message is UTF-8 text in pieces:
 *
 *     0     1 = the message begins here, 2 = it ends here (3 = both)
 *     1..   the text's bytes
 *
 * The texts have lines. Whoever ever saw a QR code has the room's key and could answer a device in the
 * app's place, so the app shows first that it is the one, and only then gets the code or the token:
 *
 *   page  "hello", kCompanionVersion, "token" or "code", the device's id ("" with a code), a random text,
 *         the device's name, its kind ("phone", "tablet", "computer")
 *   app   "app", CompanionProof(): it knows this code, or this device, and nobody sits in between
 *   page  "secret", the token or the code
 *   app   "wait" (somebody has to allow it here), or "ok", its id, its token, its rights
 *
 * While it waits both show CompanionNumber(): somebody else who saw the code has another one on their screen.
 *
 * Instead of any of the app's: "no" and why ("version", "code", "token", "denied", "full"). After "ok" the
 * text is the app's (JSON, docs/companion.md).
 */

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "crypto.h"
#include "meet.h"
#include "web.h"

namespace coplay {

constexpr int kCompanionVersion = 1;
constexpr uint32_t kCompanionCodeMs = 10 * 60 * 1000;
/** Devices connected at once; one more is told "full". */
constexpr size_t kCompanionMaxConnected = 6;
constexpr size_t kCompanionMaxName = 40;
/** The longest message a page may send, and the longest one it gets. */
constexpr size_t kCompanionMaxIn = 64 * 1024;
constexpr size_t kCompanionMaxOut = 2 * 1024 * 1024;

enum class CompanionRights : uint8_t
{
	Look = 1,       // sees, changes nothing
	Stream = 2,     // the stream, its scenes and alerts, the chats and the queue
	Everything = 3
};

struct CompanionDevice
{
	std::string id;
	/** CompanionTokenMark() of its token: the token itself is only in its browser, no copy of the app's settings lets anybody in. */
	std::string mark;
	std::string name;
	std::string kind;
	CompanionRights rights = CompanionRights::Look;
};

std::string CompanionTokenMark(const std::string &token);

/**
 * What only the app behind this very connection can say. `known` is the code, or the mark of the device's
 * token; the two certificates are the connection's: somebody in between has others on each side.
 */
std::string CompanionProof(const std::string &known, const std::string &random, const std::array<uint8_t, kWebFingerprintSize> &app,
	const std::array<uint8_t, kWebFingerprintSize> &device);

/** Two digits of a proof, for the question here and the screen of the device it is about. */
std::string CompanionNumber(const std::string &proof);

struct CompanionConfig
{
	Secret secret{};
	MeetConfig meet;
	WebConfig web;
	/** For tests: something else than CreateWebGateway(). */
	WebGatewayFactory web_factory;
	/** Those allowed before. */
	std::vector<CompanionDevice> devices;
	/** For tests: the clock. */
	std::function<uint64_t()> now_ms;
};

/** All of them come from threads of the companion, one at a time for each peer, and never under a lock of it. */
struct CompanionCallbacks
{
	/** A device with a right code waits for Allow() or Deny(); `number` stands on its screen. */
	std::function<void(uint64_t peer, const std::string &name, const std::string &kind, const std::string &number)> on_ask;
	/** It is in. Whoever handles this later asks Who() again: by then it may be forgotten, or gone. */
	std::function<void(uint64_t peer, const CompanionDevice &device)> on_open;
	std::function<void(uint64_t peer, const std::string &text)> on_message;
	/** It is gone, also one that only waited. */
	std::function<void(uint64_t peer)> on_closed;
	/** Devices() is another list now: to be kept. */
	std::function<void()> on_devices;
	std::function<void(const std::string &)> on_log;
};

class Companion
{
	public:
		Companion(const CompanionConfig &config, const CompanionCallbacks &callbacks);
		~Companion();
		Companion(const Companion &) = delete;
		Companion &operator=(const Companion &) = delete;

		/** A new pairing code, for a QR code on the screen; the one before does not work any more. */
		std::string NewCode();
		/** No code works until the next one (the QR code is not shown any more). */
		void EndCode();
		/** "https://<page>/companion/#KEY?p=CODE", with meet= and stun= as in a browser guest's link (WebInviteLink). */
		std::string Link(const std::string &page_url, const std::string &code, const std::string &meet = std::string(),
			const std::string &stun = std::string()) const;

		void Allow(uint64_t peer, CompanionRights rights);
		void Deny(uint64_t peer);
		/** @return false if this device is not in */
		bool Send(uint64_t peer, const std::string &text);
		/** Bytes on their way to it: the next state can wait while there are many. */
		size_t Waiting(uint64_t peer);
		/** The device of this connection as it is now; false if none is in there (any more). */
		bool Who(uint64_t peer, CompanionDevice &device);

		std::vector<CompanionDevice> Devices();
		void SetRights(const std::string &id, CompanionRights rights);
		void Rename(const std::string &id, const std::string &name);
		/** Its token does not work any more, and it is out if it is in. */
		void Forget(const std::string &id);

		MeetState State();

	private:
		struct Peer
		{
			enum class Stage { New, Named, Asking, In, Refused };
			Stage stage = Stage::New;
			uint64_t since = 0;
			std::string in;
			bool in_message = false;
			bool by_token = false;
			std::string name;
			std::string kind;
			std::string number;
			std::string id; // of the device: what it said, and what it is once it is in
		};

		void OnNotes(const std::vector<std::string> &texts);
		void OnAnswers();
		/** Connections that never said who they are, or were told no, and stay; and who waits longer for a word than a code lives. */
		void Sweep();
		void OnMessage(uint64_t peer, const uint8_t *data, size_t size);
		void OnText(uint64_t peer, const std::string &text);
		void OnHello(uint64_t peer, const std::string &text);
		void OnSecret(uint64_t peer, const std::string &text);
		void OnClosed(uint64_t peer);
		void Refuse(uint64_t peer, const char *why);
		bool SendPieces(uint64_t peer, const std::string &text);
		/** False: it is not in, it was told why or is gone. */
		bool LetIn(uint64_t peer, const std::string &id, const std::string &token);
		/** How many are in, with the mutex. */
		size_t In() const;
		uint64_t Now() const;

		const CompanionConfig config;
		const CompanionCallbacks callbacks;
		std::mutex mutex;
		// with mutex
		std::vector<CompanionDevice> devices;
		std::map<uint64_t, Peer> peers;
		std::vector<uint64_t> seen;
		std::string code;
		uint64_t code_until = 0;
		// Set once in the constructor. The worker ends first, then the gateway
		std::unique_ptr<WebGateway> web;
		std::unique_ptr<MeetWorker> worker;
};

} // namespace coplay

#endif // COPLAY_COMPANION_H
