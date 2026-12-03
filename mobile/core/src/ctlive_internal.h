// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: what the sessions hand to the live stream (ctlive.cpp) by themselves, and the
// RTMP or RTMPS connection it sends over (ctlive_rtmp.cpp). Every tap does nothing while the stream
// does not run, except remembering the newest parameter sets of the picture.

#ifndef CTLIVE_INTERNAL_H
#define CTLIVE_INTERNAL_H

#include "ctlive.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// OpenSSL's (SSL_CTX, SSL, BIO), without its headers here
struct ssl_ctx_st;
struct ssl_st;
struct bio_st;

namespace ctlive {

/** Asks the session `source` for a key frame of its picture. */
using AskKey = void (*)(void *source);

/** A session's picture: its parameter sets (codec as ct_callbacks.video_config), and each frame. */
void VideoConfig(void *source, AskKey ask, int codec, int width, int height, const uint8_t *data, size_t size);
void VideoFrame(void *source, AskKey ask, const uint8_t *data, size_t size, bool key);
/** This device's own screen while hosting it: H.264 Annex B from the app's encoder, parameter sets in band. */
void DeviceSize(void *source, int width, int height);
void DeviceVideo(void *source, AskKey ask, const uint8_t *data, size_t size);
/** Sound for the mix (ct_live_pcm). */
void Sound(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate);
/**
 * The session is going away (at the start of its _free): never asked for anything again, and what it
 * still hands over is ignored. Waits for an ask in progress. SourceFreed() right before it is deleted.
 */
void SourceGone(void *source);
void SourceFreed(void *source);

/** A Twitch login as the room list takes it: 3 to 25 of a-z, 0-9 and _. */
bool TwitchLogin(const std::string &login);
/** The room's "twitch" for the list: the valid logins in order, each once, at most 9, as "a,b,c". */
std::string RoomTwitch(const std::vector<std::string> &logins);
/** The host's own first, then its guests' (coplay::GuestInfo::twitch). */
template<typename Guests>
std::string RoomTwitch(const std::string &own, const Guests &guests)
{
	std::vector<std::string> logins = {own};
	for(const auto &g : guests)
		logins.push_back(g.twitch);
	return RoomTwitch(logins);
}

// ---- the connection (ctlive_rtmp.cpp)

struct Url
{
	bool tls = false;
	std::string host;
	int port = 0;
	bool port_given = false;
	std::string app;
	/** The stream key (with its query): never logged or shown. */
	std::string playpath;
	std::string tc_url;
	/** scheme://host[:port], for the numbers and the words. */
	std::string shown;
};

/** rtmp://host[:port]/app[/more]/key[?query]: false if it is not one. */
bool ParseUrl(const std::string &text, Url &out);

struct Metadata
{
	int width = 0;
	int height = 0;
	int fps = 30;
	int video_kbps = 0;
	int audio_kbps = 0;
};

class Rtmp
{
	public:
		Rtmp();
		~Rtmp();
		Rtmp(const Rtmp &) = delete;
		Rtmp &operator=(const Rtmp &) = delete;

		/**
		 * Connects, shakes hands, publishes. False with the reason in words (never with the key).
		 * `stop` cuts it short.
		 */
		bool Open(const Url &url, const std::string &ca_file, const std::atomic<bool> &stop, std::string &error);
		bool SendMetadata(const Metadata &meta);
		/** One FLV tag's body as an RTMP message: 8 sound, 9 picture. */
		bool Send(uint8_t type, uint32_t timestamp, const uint8_t *data, size_t size);
		/** Takes what the server sent meanwhile (acknowledgements, pings); false once the connection is gone. */
		bool Poll();
		/** Ends it: says goodbye first when `graceful`. */
		void Close(bool graceful);
		/** Why the last call failed, in words. */
		const std::string &Error() const { return error; }
		uint64_t BytesSent() const { return bytes_sent.load(); }

	private:
		struct InChunk
		{
			uint32_t timestamp = 0;
			uint32_t delta = 0;
			uint32_t length = 0;
			uint8_t type = 0;
			uint32_t stream = 0;
			bool extended = false;
			std::vector<uint8_t> payload;
		};
		struct Command
		{
			std::string name;
			double txn = 0;
			std::vector<double> numbers;
			std::map<std::string, std::string> props;
		};

		bool Connect(const Url &url, std::string &why);
		bool StartTls(const Url &url, const std::string &ca_file, std::string &why);
		bool Handshake();
		bool SendRaw(const uint8_t *data, size_t size);
		/** >0 bytes, 0 nothing within `timeout_ms`, <0 closed or failed. */
		int RecvRaw(uint8_t *data, size_t size, int timeout_ms);
		bool Write(const uint8_t *data, size_t size);
		int ReadSome(uint8_t *data, size_t size, int timeout_ms);
		bool ReadExact(uint8_t *data, size_t size, int timeout_ms);
		bool FlushTls();
		void WriteMessage(int csid, uint8_t type, uint32_t timestamp, uint32_t stream, const uint8_t *data, size_t size, std::vector<uint8_t> &out);
		bool SendMessage(int csid, uint8_t type, uint32_t timestamp, uint32_t stream, const std::vector<uint8_t> &body);
		/** Parses what came in; protocol messages are answered, commands go to `commands`. */
		bool TakeIncoming(std::vector<Command> *commands);
		bool HandleMessage(InChunk &m, std::vector<Command> *commands);
		/** Waits for the command answering `txn` (or an onStatus when txn < 0). */
		bool WaitFor(double txn, const char *status_name, Command &out, int timeout_ms);
		std::string Scrub(const std::string &words) const;

		int fd = -1;
		::ssl_ctx_st *ctx = nullptr;
		::ssl_st *ssl = nullptr;
		::bio_st *rbio = nullptr;
		::bio_st *wbio = nullptr;
		const std::atomic<bool> *stop = nullptr;
		std::string error;
		std::string key;
		uint32_t stream_id = 0;
		bool published = false;
		/** Saying goodbye: a stalled upload is given up after two seconds, not fifteen. */
		bool closing = false;
		uint32_t out_chunk = 128;
		uint32_t in_chunk = 128;
		uint32_t window = 0;
		uint64_t received = 0;
		uint64_t acked = 0;
		double next_txn = 1;
		std::vector<uint8_t> inbuf;
		std::map<uint32_t, InChunk> chunks;
		std::atomic<uint64_t> bytes_sent{0};
};

} // namespace ctlive

#endif
