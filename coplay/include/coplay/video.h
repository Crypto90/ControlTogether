// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_VIDEO_H
#define COPLAY_VIDEO_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "protocol.h"

namespace coplay {

enum class FrameKind
{
	Config, // parameter sets only (SPS/PPS/VPS), no picture
	Key,    // IDR / IRAP picture, decodable on its own
	Delta   // depends on earlier pictures
};

/**
 * Looks at the NAL unit types of an Annex B buffer as delivered by the console. AV1 (a game
 * computer's, from 1.0.0) comes as OBUs with their sizes (the low overhead format), and a key
 * frame there has the sequence header in front of it (PcCapture puts it there).
 */
FrameKind ClassifyFrame(VideoCodec codec, const uint8_t *data, size_t size);
/** Whether AV1's (or AV1 HDR's) OBUs; else H.264 and H.265 in Annex B. */
inline bool IsAv1(VideoCodec codec) { return codec == VideoCodec::Av1 || codec == VideoCodec::Av1Hdr; }
/** HDR10: 10 bits, BT.2020 with PQ. */
inline bool IsHdr(VideoCodec codec) { return codec == VideoCodec::H265Hdr || codec == VideoCodec::Av1Hdr; }

/** Host side: keeps recently sent frames so lost fragments can be sent again. */
class FrameCache
{
	public:
		struct Entry
		{
			uint32_t frame_seq = 0;
			uint8_t flags = 0;
			uint8_t frames_lost = 0;
			uint32_t capture_ms = 0;
			std::shared_ptr<const std::vector<uint8_t>> data;
		};

		explicit FrameCache(size_t max_frames = 120, size_t max_bytes = 32 * 1024 * 1024);

		void Put(const Entry &entry);
		const Entry *Find(uint32_t frame_seq) const;
		void Clear();

	private:
		size_t max_frames;
		size_t max_bytes;
		size_t bytes = 0;
		std::deque<Entry> entries;
};

/** The most fragments sent again for one Nack. */
constexpr size_t kMaxRetransmitFragmentsPerNack = 256;

/**
 * What one guest may be sent again of its picture (Nack), on the host and on the relay: half of what
 * it was sent the first time, and on top of that a whole key frame and one full Nack at once, each
 * twice. A line that loses a fifth of everything gets all of it back within that, also from far away,
 * where much is asked for in bursts; one that loses more than can be made good this way gets a new key
 * frame instead. Never more than three times what it was sent at all, though: a guest that has just come
 * has what its first key frame needs. Each fragment goes out for three requests at most: a guest gives
 * up on a frame after about as many rounds.
 */
class ResendBudget
{
	public:
		/** The guest is sent `bytes` of a frame of `frame_bytes` for the first time. */
		void OnSent(size_t bytes, bool key, size_t frame_bytes);
		/**
		 * The guest asks for a fragment. @return how many copies of it (`bytes` each) go out now, counted
		 * as sent: 0, 1 or 2. Two for a second request (the first copy got lost too), or at once to a
		 * guest that loses a lot, but only while a quarter of the budget is left.
		 */
		uint32_t Answer(uint32_t frame_seq, uint16_t fragment, size_t bytes, bool lossy, uint64_t now_ms);
		/** Something was sent again that Answer() did not count: what a relay passes on from the host. */
		void Charge(size_t bytes) { used += bytes; }
		/** Nothing more goes out again until more of the picture has been sent. */
		bool Empty() const { return used >= Limit(); }
		/** Whether the last request got less than it asked for because the budget is used up; asking resets it. */
		bool TakeRefused();
		/** True once: when the guest has kept asking for more than its budget for several seconds. */
		bool KeepsAsking(uint64_t now_ms);
		/**
		 * The guest asks for a piece of a player's picture or look (BlobRequest): false once it had as many
		 * this second as it gets.
		 */
		bool TakeBlobChunk(uint64_t now_ms);

	private:
		friend class ResendBudgets;
		size_t Limit() const;

		size_t used = 0;
		size_t key_bytes = 0;
		/** What it was sent the first time, as far as Limit() goes by it. */
		size_t sent = 0;
		bool refused = false;
		uint64_t over_since_ms = 0;
		uint64_t over_last_ms = 0;
		bool told = false;
		/** Requests answered for a fragment lately, and when last (key: frame_seq << 16 | fragment); kMaxAnswered at most. */
		std::map<uint64_t, std::pair<uint8_t, uint64_t>> answered;
		uint64_t forgotten_ms = 0;
		/** Pieces of pictures and looks it asked for in the current second. */
		uint32_t blob_chunks = 0;
		uint64_t blob_chunks_second = 0;
};

/**
 * The budgets of guests that left lately, by the network they came from (Address::Network()): who comes
 * from there next goes on with one of them. So joining again, under whatever name, is no new budget;
 * several who are in at once from one network have one each.
 */
class ResendBudgets
{
	public:
		void Keep(const std::string &network, ResendBudget budget, uint64_t now_ms);
		/** For a guest that comes from this network: of those kept the one with the most used, else a new one. */
		ResendBudget Take(const std::string &network, uint64_t now_ms);

	private:
		struct Left
		{
			std::string network;
			ResendBudget budget;
			uint64_t at_ms = 0;
		};
		std::deque<Left> left; // the latest last
};

/**
 * Builds the payload of one Video packet.
 * @return false if frag_index is out of range
 */
bool BuildVideoFragment(const FrameCache::Entry &entry, uint32_t frag_index, bool retransmit, std::vector<uint8_t> &payload);

/**
 * How many parity groups a frame of `frag_count` fragments gets with one parity for every
 * `group_size` of them. The groups interleave: fragment i is in group i % groups, so a burst
 * of lost packets hits as many groups as it is long, each once.
 */
inline uint32_t VideoParityGroups(uint32_t frag_count, uint32_t group_size)
{
	if(frag_count == 0 || group_size == 0)
		return 0;
	return (frag_count + group_size - 1) / group_size;
}

/**
 * One parity packet for every so many fragments of a frame, for a receiver that loses `permille` of
 * the picture on the way; 0: none. One parity makes one lost fragment of its group again at once,
 * which saves a round trip of asking, and every frame after it waits for that too: a frame of 1080p
 * at 15 Mbit/s is about 28 fragments, so the groups have to be small for most frames to come
 * through whole. It costs 1/group more upload for that receiver only. On from 0.5 %, off again only
 * below 0.3 %, so that it does not flap. A co-play host chooses it for each guest, a game computer
 * for its app (kGcFeatureParity).
 */
inline uint32_t VideoParityGroupFor(uint16_t permille, uint32_t current)
{
	if(permille < 3 || (permille < 5 && current == 0))
		return 0;
	if(permille < 15)
		return 8;
	if(permille < 30)
		return 5;
	if(permille < 60)
		return 4;
	return 3;
}

/**
 * Builds the payload of one VideoParity packet: the frame's VideoFragmentHeader with frag_index
 * the group and frag_count the frame's fragments, then the number of groups (u16), then the XOR of
 * the group's fragments, each filled up with zeros to kVideoFragmentSize.
 * @return false if group is out of range
 */
bool BuildVideoParity(const FrameCache::Entry &entry, uint32_t group, uint32_t groups, std::vector<uint8_t> &payload);

struct AssembledFrame
{
	uint32_t frame_seq = 0;
	bool key = false;
	bool recovered = false;
	uint32_t frames_lost = 0;
	/** Host clock (milliseconds, wraps) when the frame came from the console. */
	uint32_t capture_ms = 0;
	std::vector<uint8_t> data;
};

/**
 * Guest side: puts fragments back together and hands out frames strictly in
 * order. A decoder cannot use a frame whose predecessor is missing, so after
 * an unrecoverable loss nothing is handed out until the next key frame.
 */
class FrameAssembler
{
	public:
		struct Config
		{
			/** Wait this long after the last sign of life of a frame before asking for its missing parts. */
			uint32_t nack_delay_ms = 5;
			/** Ask again for the same parts at most this often. */
			uint32_t nack_interval_ms = 40;
			/**
			 * Give up on the frame that blocks delivery once it is this far behind the
			 * newest frame, and wait for a key frame instead.
			 */
			uint32_t max_wait_ms = 150;
			/** While waiting for a key frame, ask for one at most this often. */
			uint32_t keyframe_interval_ms = 500;
			/** With SetStep: only the other step has come for this long, one after the other, so its parameter sets got lost. */
			uint32_t other_step_ms = 300;
			/**
			 * A safety bound only: giving up on a frame is max_wait_ms's job (it follows the round
			 * trip). 64 was about a second at 60 frames a second, as long as the wait for a repair
			 * from 300 ms away: guests that far gave up on frames whose repair was on its way.
			 */
			size_t max_pending_frames = 256;
		};

		struct Stats
		{
			uint64_t fragments = 0;
			uint64_t duplicate_fragments = 0;
			uint64_t frames_delivered = 0;
			uint64_t frames_dropped = 0;
			uint64_t nack_fragments = 0;
			uint64_t keyframe_requests = 0;
			/** Fragments made again from a VideoParity packet instead of asking for them. */
			uint64_t parity_recovered = 0;
		};

		FrameAssembler();
		explicit FrameAssembler(const Config &config);

		/** Drops everything and waits for a key frame. */
		void Reset();
		/**
		 * Drops everything and waits for the key frame that is on its way: the host switched this
		 * guest to another picture, whose parameter sets come right before its key frame. Asked
		 * for only if it does not come within keyframe_interval_ms.
		 */
		void ResetForKeyOnItsWay(uint64_t now_ms);

		/** @return false if the fragment is malformed */
		bool OnFragment(const VideoFragmentHeader &header, const uint8_t *data, size_t size, uint64_t now_ms);
		/**
		 * A VideoParity packet: its header, the number of groups, and the parity itself. With it, one
		 * missing fragment of the group is made again at once. @return false if it is malformed
		 */
		bool OnParity(const VideoFragmentHeader &header, uint16_t groups, const uint8_t *parity, size_t size, uint64_t now_ms);
		/**
		 * The share of the picture's fragments that got lost on the way lately, per thousand, before
		 * anything was sent again or made from parity (what the host needs to know to send parity).
		 */
		uint16_t LossPermille() const { return loss_permille; }
		/**
		 * How often LossPermille() was measured so far (every two seconds, once enough of the picture
		 * came to tell): a still picture sends too little, and the last measurement stays until then.
		 */
		uint32_t LossMeasurements() const { return loss_measurements; }

		/** Next frame for the decoder, if one is ready. */
		bool PopReady(AssembledFrame &frame);

		/**
		 * Call regularly. Fills in what to ask the host to send again and
		 * whether to ask it for a new key frame.
		 */
		void Poll(uint64_t now_ms, std::vector<NackEntry> &nacks, bool &need_keyframe);

		/** Lets retry timing follow the measured round trip time. */
		void SetRttMs(uint32_t rtt_ms);
		/**
		 * Takes only frames of this step (PictureStep, by their frame_seq); -1: all. What still comes
		 * of a step that was left (late, or sent again) would otherwise look like frames far ahead.
		 * Where nothing but the other step comes (Config::other_step_ms), the host has switched and the
		 * parameter sets that say so got lost: a key frame is asked for, they come with it.
		 */
		void SetStep(int step) { only_step = step; }

		bool WaitingForKey() const { return waiting_for_key; }
		const Stats &GetStats() const { return stats; }

	private:
		struct Pending
		{
			VideoFragmentHeader header;
			std::vector<uint8_t> data;
			std::vector<bool> received;
			uint32_t received_count = 0;
			uint64_t first_ms = 0;
			uint64_t last_rx_ms = 0;
			uint64_t last_nack_ms = 0;
			/** Parity per group (empty: none came), and how many groups the host made. */
			std::vector<std::vector<uint8_t>> parity;
			uint16_t groups = 0;

			bool Complete() const { return received_count == header.frag_count; }
		};

		/** The frame's entry, made if it is new; end() if what comes for it is of no use any more. */
		std::map<uint32_t, Pending>::iterator Admit(const VideoFragmentHeader &h, uint64_t now_ms);
		/** Makes the one fragment of a group that is missing from its parity, if that is all that is missing. */
		void Repair(Pending &p, uint32_t group);
		/** Counts what arrived of the picture the first time, for LossPermille(). */
		void CountForLoss(uint32_t frame_seq, uint16_t frag_count, bool is_new, uint64_t now_ms);
		void Deliver();
		void StartWaitingForKey();
		void CollectNack(uint32_t seq, Pending &p, uint64_t now_ms, std::vector<NackEntry> &nacks);
		uint32_t NackIntervalMs() const;
		uint32_t MaxWaitMs() const;

		Config config;
		Stats stats;
		std::map<uint32_t, Pending> pending;
		std::deque<AssembledFrame> ready;
		bool waiting_for_key = true;
		uint32_t next_seq = 0;
		uint32_t lost_since_delivery = 0;
		bool recovered_pending = false;
		bool delivered_any = false;
		uint32_t last_delivered_capture_ms = 0;
		uint64_t last_keyframe_request_ms = 0;
		bool keyframe_request_due = true;
		uint32_t rtt_ms = 0;
		int only_step = -1;
		/** The other step's fragments since the last one of ours: when the first and the last came (0: none). */
		uint64_t other_step_since_ms = 0;
		uint64_t other_step_last_ms = 0;
		/** When a whole-frame Nack was last sent for a frame of which nothing has arrived. */
		std::map<uint32_t, uint64_t> missing_nack_ms;
		// LossPermille(): fragments the host sent the first time, and those that arrived, in a window
		uint64_t loss_window_ms = 0;
		uint32_t loss_expected = 0;
		uint32_t loss_arrived = 0;
		uint32_t loss_newest_seq = 0;
		bool loss_have_newest = false;
		uint32_t loss_average_fragments = 0;
		uint16_t loss_permille = 0;
		bool loss_measured = false;
		uint32_t loss_measurements = 0;
		/** Whether the last Admit() made the frame's entry. */
		bool admitted_new = false;
};

} // namespace coplay

#endif // COPLAY_VIDEO_H
