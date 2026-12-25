// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/video.h>
#include <coplay/socket.h>

#include <algorithm>
#include <cstring>

namespace coplay {

/** AV1's OBUs (low overhead format, each with its size): a sequence header and a frame is a key frame. */
static FrameKind ClassifyAv1(const uint8_t *data, size_t size)
{
	bool sequence_header = false, frame = false;
	size_t p = 0;
	while(p < size)
	{
		const uint8_t header = data[p];
		if(header & 0x80)
			break; // obu_forbidden_bit: not AV1
		const unsigned type = (header >> 3) & 0x0f;
		size_t at = p + 1 + ((header >> 2) & 1); // with obu_extension_flag a byte more
		size_t obu_size = 0;
		if(header & 0x02)
		{
			// obu_has_size_field: leb128
			unsigned shift = 0;
			bool done = false;
			while(at < size && shift < 56)
			{
				const uint8_t b = data[at++];
				obu_size |= static_cast<size_t>(b & 0x7f) << shift;
				shift += 7;
				if(!(b & 0x80))
				{
					done = true;
					break;
				}
			}
			if(!done)
				break;
		}
		else
			obu_size = at <= size ? size - at : 0; // the last OBU, to the end
		if(type == 1)
			sequence_header = true; // OBU_SEQUENCE_HEADER
		else if(type == 3 || type == 6)
			frame = true; // OBU_FRAME_HEADER, OBU_FRAME
		if(at > size || obu_size > size - at)
			break;
		p = at + obu_size;
	}
	if(sequence_header)
		return frame ? FrameKind::Key : FrameKind::Config;
	return FrameKind::Delta;
}

FrameKind ClassifyFrame(VideoCodec codec, const uint8_t *data, size_t size)
{
	if(IsAv1(codec))
		return ClassifyAv1(data, size);
	bool has_parameter_set = false;
	size_t i = 0;
	while(i + 3 < size)
	{
		// Annex B start code: 00 00 01 (a 4 byte 00 00 00 01 ends in the same three bytes)
		if(!(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1))
		{
			i++;
			continue;
		}
		uint8_t nal = data[i + 3];
		i += 4;
		if(codec == VideoCodec::H264)
		{
			unsigned type = nal & 0x1f;
			if(type == 5)
				return FrameKind::Key;
			if(type >= 1 && type <= 4)
				return FrameKind::Delta;
			if(type == 7 || type == 8)
				has_parameter_set = true;
		}
		else
		{
			unsigned type = (nal >> 1) & 0x3f;
			if(type >= 16 && type <= 23)
				return FrameKind::Key;
			if(type <= 15)
				return FrameKind::Delta;
			if(type >= 32 && type <= 34)
				has_parameter_set = true;
		}
	}
	return has_parameter_set ? FrameKind::Config : FrameKind::Delta;
}

FrameCache::FrameCache(size_t max_frames, size_t max_bytes) : max_frames(max_frames), max_bytes(max_bytes) {}

void FrameCache::Put(const Entry &entry)
{
	// Find() relies on consecutive sequence numbers
	if(!entries.empty() && entry.frame_seq != entries.back().frame_seq + 1)
		Clear();
	entries.push_back(entry);
	bytes += entry.data ? entry.data->size() : 0;
	while(entries.size() > 1 && (entries.size() > max_frames || bytes > max_bytes))
	{
		bytes -= entries.front().data ? entries.front().data->size() : 0;
		entries.pop_front();
	}
}

const FrameCache::Entry *FrameCache::Find(uint32_t frame_seq) const
{
	if(entries.empty())
		return nullptr;
	uint32_t first = entries.front().frame_seq;
	if(frame_seq < first || frame_seq - first >= entries.size())
		return nullptr;
	return &entries[frame_seq - first];
}

void FrameCache::Clear()
{
	entries.clear();
	bytes = 0;
}

/** A fragment goes out again for this many requests at most. */
static const uint8_t kMaxAnswersPerFragment = 3;
/** How long a fragment's requests are remembered: its frame is shown or given up on long before. */
static const uint64_t kAnswersMemoryMs = 5000;
/** And how many fragments' at once: three times what a line gets that loses a fifth of 50 Mbit/s. */
static const size_t kMaxAnswered = 16384;
/** A guest whose requests go beyond its budget for this long, without a pause this long, keeps asking for too much. */
static const uint64_t kKeepsAskingMs = 5000;
static const uint64_t kKeepsAskingPauseMs = 2000;
/** Pieces of pictures and looks a guest gets a second at most; the apps and the page ask for 240. */
static const uint32_t kMaxBlobChunksPerSecond = 400;
/** How long the budget of a guest that left is kept, and how many of them. */
static const uint64_t kBudgetKeptMs = 60000;
static const size_t kMaxBudgetsKept = 64;

size_t ResendBudget::Limit() const
{
	return std::min(3 * sent, 2 * (key_bytes + kMaxRetransmitFragmentsPerNack * kVideoFragmentSize));
}

void ResendBudget::OnSent(size_t bytes, bool key, size_t frame_bytes)
{
	if(key)
		key_bytes = std::min(frame_bytes, kMaxVideoFrameSize);
	sent = std::min(sent + bytes, 2 * kMaxVideoFrameSize);
	used -= std::min(used, bytes / 2);
}

uint32_t ResendBudget::Answer(uint32_t frame_seq, uint16_t fragment, size_t bytes, bool lossy, uint64_t now_ms)
{
	if(Empty())
	{
		refused = true;
		return 0;
	}
	if(answered.size() > 512 && ElapsedMs(now_ms, forgotten_ms) >= 500)
	{
		forgotten_ms = now_ms;
		for(auto it = answered.begin(); it != answered.end();)
			it = ElapsedMs(now_ms, it->second.second) > kAnswersMemoryMs ? answered.erase(it) : std::next(it);
	}
	const uint64_t key = (static_cast<uint64_t>(frame_seq) << 16) | fragment;
	if(answered.size() >= kMaxAnswered && !answered.count(key))
	{
		refused = true;
		return 0;
	}
	auto &a = answered[key];
	if(a.first >= kMaxAnswersPerFragment)
		return 0;
	a.first++;
	a.second = now_ms;
	// Asked for again: that copy got lost too, and from far away there is time for about two rounds
	// before the guest gives up on the frame and everybody gets a key frame
	const uint32_t copies = (a.first >= 2 || lossy) && used + 2 * bytes <= Limit() / 4 * 3 ? 2 : 1;
	used += copies * bytes;
	return copies;
}

bool ResendBudget::TakeRefused()
{
	const bool was = refused;
	refused = false;
	return was;
}

bool ResendBudget::KeepsAsking(uint64_t now_ms)
{
	if(!over_since_ms || ElapsedMs(now_ms, over_last_ms) > kKeepsAskingPauseMs)
		over_since_ms = now_ms;
	over_last_ms = now_ms;
	if(told || ElapsedMs(now_ms, over_since_ms) < kKeepsAskingMs)
		return false;
	told = true;
	return true;
}

bool ResendBudget::TakeBlobChunk(uint64_t now_ms)
{
	if(now_ms / 1000 != blob_chunks_second)
	{
		blob_chunks_second = now_ms / 1000;
		blob_chunks = 0;
	}
	return ++blob_chunks <= kMaxBlobChunksPerSecond;
}

void ResendBudgets::Keep(const std::string &network, ResendBudget budget, uint64_t now_ms)
{
	budget.answered.clear();
	left.push_back({ network, std::move(budget), now_ms });
	if(left.size() > kMaxBudgetsKept)
		left.pop_front();
}

ResendBudget ResendBudgets::Take(const std::string &network, uint64_t now_ms)
{
	while(!left.empty() && ElapsedMs(now_ms, left.front().at_ms) > kBudgetKeptMs)
		left.pop_front();
	auto most = left.end();
	for(auto it = left.begin(); it != left.end(); ++it)
	{
		if(it->network == network && (most == left.end() || it->budget.used > most->budget.used))
			most = it;
	}
	if(most == left.end())
		return ResendBudget();
	const ResendBudget budget = most->budget;
	left.erase(most);
	return budget;
}

bool BuildVideoFragment(const FrameCache::Entry &entry, uint32_t frag_index, bool retransmit, std::vector<uint8_t> &payload)
{
	if(!entry.data)
		return false;
	size_t total = entry.data->size();
	uint32_t count = VideoFragmentCount(total);
	if(frag_index >= count || count > 0xffff)
		return false;
	size_t offset = static_cast<size_t>(frag_index) * kVideoFragmentSize;
	size_t len = std::min(kVideoFragmentSize, total - offset);

	VideoFragmentHeader h;
	h.frame_seq = entry.frame_seq;
	h.frag_index = static_cast<uint16_t>(frag_index);
	h.frag_count = static_cast<uint16_t>(count);
	h.flags = static_cast<uint8_t>(entry.flags | (retransmit ? kVideoRetransmit : 0));
	h.frames_lost = entry.frames_lost;
	h.total_size = static_cast<uint32_t>(total);
	h.capture_ms = entry.capture_ms;

	payload.clear();
	payload.reserve(kVideoFragmentHeaderSize + len);
	ByteWriter w(payload);
	WriteVideoFragmentHeader(w, h);
	w.Bytes(entry.data->data() + offset, len);
	return true;
}

bool BuildVideoParity(const FrameCache::Entry &entry, uint32_t group, uint32_t groups, std::vector<uint8_t> &payload)
{
	if(!entry.data)
		return false;
	const size_t total = entry.data->size();
	const uint32_t count = VideoFragmentCount(total);
	if(count == 0 || count > 0xffff || groups == 0 || groups > count || group >= groups)
		return false;
	VideoFragmentHeader h;
	h.frame_seq = entry.frame_seq;
	h.frag_index = static_cast<uint16_t>(group);
	h.frag_count = static_cast<uint16_t>(count);
	h.flags = entry.flags;
	h.frames_lost = entry.frames_lost;
	h.total_size = static_cast<uint32_t>(total);
	h.capture_ms = entry.capture_ms;
	payload.clear();
	payload.reserve(kVideoFragmentHeaderSize + 2 + kVideoFragmentSize);
	ByteWriter w(payload);
	WriteVideoFragmentHeader(w, h);
	w.U16(static_cast<uint16_t>(groups));
	const size_t start = payload.size();
	payload.resize(start + kVideoFragmentSize, 0);
	uint8_t *parity = payload.data() + start;
	for(uint32_t i = group; i < count; i += groups)
	{
		const size_t offset = static_cast<size_t>(i) * kVideoFragmentSize;
		const size_t len = std::min(kVideoFragmentSize, total - offset);
		const uint8_t *src = entry.data->data() + offset;
		for(size_t b = 0; b < len; b++)
			parity[b] ^= src[b];
	}
	return true;
}

FrameAssembler::FrameAssembler() : FrameAssembler(Config()) {}

FrameAssembler::FrameAssembler(const Config &config) : config(config) {}

void FrameAssembler::Reset()
{
	pending.clear();
	ready.clear();
	missing_nack_ms.clear();
	waiting_for_key = true;
	keyframe_request_due = true;
	lost_since_delivery = 0;
	recovered_pending = false;
	loss_have_newest = false; // frame numbers may start anew
	other_step_since_ms = 0;
}

void FrameAssembler::ResetForKeyOnItsWay(uint64_t now_ms)
{
	Reset();
	keyframe_request_due = false;
	last_keyframe_request_ms = now_ms;
}

void FrameAssembler::SetRttMs(uint32_t rtt)
{
	rtt_ms = rtt;
}

uint32_t FrameAssembler::NackIntervalMs() const
{
	// Asking again before the answer to the last request can have arrived only wastes bandwidth
	return std::max(config.nack_interval_ms, rtt_ms + rtt_ms / 2 + 10);
}

uint32_t FrameAssembler::MaxWaitMs() const
{
	// Leave room for at least two rounds of retransmission
	return std::max(config.max_wait_ms, rtt_ms * 3 + 60);
}

bool FrameAssembler::OnFragment(const VideoFragmentHeader &h, const uint8_t *data, size_t size, uint64_t now_ms)
{
	if(h.total_size == 0 || h.total_size > kMaxVideoFrameSize)
		return false;
	if(h.frag_count != VideoFragmentCount(h.total_size) || h.frag_index >= h.frag_count)
		return false;
	size_t expected = (static_cast<uint32_t>(h.frag_index) + 1 < h.frag_count)
		? kVideoFragmentSize
		: h.total_size - static_cast<size_t>(h.frag_count - 1) * kVideoFragmentSize;
	if(size != expected)
		return false;
	if(only_step >= 0 && static_cast<int>(FrameStep(h.frame_seq)) != only_step)
	{
		// Of the step it had before: of no use any more. Or of the next one, whose parameter sets are not here (Poll)
		if(!other_step_since_ms || now_ms - other_step_last_ms >= config.other_step_ms)
			other_step_since_ms = now_ms;
		other_step_last_ms = now_ms;
		return true;
	}
	other_step_since_ms = 0;

	stats.fragments++;

	if(!waiting_for_key && h.frame_seq < next_seq)
	{
		stats.duplicate_fragments++; // already delivered or given up on
		return true;
	}

	auto it = Admit(h, now_ms);
	if(it == pending.end())
		return true;
	if(it->second.header.total_size != h.total_size || it->second.header.frag_count != h.frag_count)
		return false;
	CountForLoss(h.frame_seq, h.frag_count, admitted_new, now_ms);
	if(!(h.flags & kVideoRetransmit))
		loss_arrived++;

	Pending &p = it->second;
	if(p.received[h.frag_index])
	{
		stats.duplicate_fragments++;
		return true;
	}
	std::memcpy(p.data.data() + static_cast<size_t>(h.frag_index) * kVideoFragmentSize, data, size);
	p.received[h.frag_index] = true;
	p.received_count++;
	p.last_rx_ms = now_ms;
	if(p.groups)
		Repair(p, h.frag_index % p.groups);

	if(p.Complete())
		Deliver();
	return true;
}

std::map<uint32_t, FrameAssembler::Pending>::iterator FrameAssembler::Admit(const VideoFragmentHeader &h, uint64_t now_ms)
{
	admitted_new = false;
	auto it = pending.find(h.frame_seq);
	if(it != pending.end())
		return it;
	if(pending.size() >= config.max_pending_frames)
	{
		if(h.frame_seq < pending.begin()->first)
			return pending.end(); // older than everything we keep
		// Hopelessly behind: frames pile up faster than they complete
		if(!waiting_for_key)
			StartWaitingForKey();
		if(pending.size() >= config.max_pending_frames)
		{
			stats.frames_dropped++;
			pending.erase(pending.begin());
		}
	}
	Pending p;
	p.header = h;
	p.header.flags = static_cast<uint8_t>(h.flags & (kVideoKey | kVideoRecovered));
	p.data.resize(h.total_size);
	p.received.assign(h.frag_count, false);
	p.first_ms = now_ms;
	p.last_rx_ms = now_ms;
	it = pending.emplace(h.frame_seq, std::move(p)).first;
	missing_nack_ms.erase(h.frame_seq);
	admitted_new = true;
	return it;
}

bool FrameAssembler::OnParity(const VideoFragmentHeader &h, uint16_t groups, const uint8_t *parity, size_t size, uint64_t now_ms)
{
	if(h.total_size == 0 || h.total_size > kMaxVideoFrameSize)
		return false;
	if(h.frag_count != VideoFragmentCount(h.total_size) || groups == 0 || groups > h.frag_count || h.frag_index >= groups)
		return false;
	if(size != kVideoFragmentSize)
		return false;
	if(only_step >= 0 && static_cast<int>(FrameStep(h.frame_seq)) != only_step)
		return true;
	if(!waiting_for_key && h.frame_seq < next_seq)
		return true; // shown or given up on already
	auto it = Admit(h, now_ms);
	if(it == pending.end())
		return true;
	Pending &p = it->second;
	if(p.header.total_size != h.total_size || p.header.frag_count != h.frag_count)
		return false;
	CountForLoss(h.frame_seq, h.frag_count, admitted_new, now_ms);
	if(p.groups == 0)
	{
		p.groups = groups;
		p.parity.assign(groups, std::vector<uint8_t>());
	}
	else if(p.groups != groups)
		return true; // another split of the same frame: the first one counts
	if(!p.parity[h.frag_index].empty() || p.Complete())
		return true;
	p.parity[h.frag_index].assign(parity, parity + size);
	// The gaps are no reason to ask yet: the parity may close them
	p.last_rx_ms = now_ms;
	Repair(p, h.frag_index);
	if(p.Complete())
		Deliver();
	return true;
}

void FrameAssembler::Repair(Pending &p, uint32_t group)
{
	if(group >= p.groups || p.parity[group].empty())
		return;
	const uint32_t count = p.header.frag_count;
	uint32_t missing = 0, which = 0;
	for(uint32_t i = group; i < count; i += p.groups)
	{
		if(!p.received[i])
		{
			missing++;
			which = i;
		}
	}
	if(missing != 1)
		return;
	std::vector<uint8_t> made = std::move(p.parity[group]);
	p.parity[group].clear();
	for(uint32_t i = group; i < count; i += p.groups)
	{
		if(i == which)
			continue;
		const size_t offset = static_cast<size_t>(i) * kVideoFragmentSize;
		const size_t len = std::min(kVideoFragmentSize, static_cast<size_t>(p.header.total_size) - offset);
		const uint8_t *src = p.data.data() + offset;
		for(size_t b = 0; b < len; b++)
			made[b] ^= src[b];
	}
	const size_t offset = static_cast<size_t>(which) * kVideoFragmentSize;
	const size_t len = std::min(kVideoFragmentSize, static_cast<size_t>(p.header.total_size) - offset);
	std::memcpy(p.data.data() + offset, made.data(), len);
	p.received[which] = true;
	p.received_count++;
	stats.parity_recovered++;
}

void FrameAssembler::CountForLoss(uint32_t frame_seq, uint16_t frag_count, bool is_new, uint64_t now_ms)
{
	if(!loss_window_ms)
		loss_window_ms = now_ms;
	if(!is_new)
		return;
	if(loss_have_newest && FrameStep(frame_seq) == FrameStep(loss_newest_seq))
	{
		if(frame_seq > loss_newest_seq)
		{
			// Frames in between of which nothing came: lost as a whole, as big as frames are lately
			const uint32_t gap = frame_seq - loss_newest_seq - 1;
			if(gap < 120)
				loss_expected += gap * loss_average_fragments;
			loss_newest_seq = frame_seq;
		}
		else if(loss_expected >= loss_average_fragments)
			loss_expected -= loss_average_fragments; // counted as lost above, but here it is
	}
	else
	{
		loss_newest_seq = frame_seq;
		loss_have_newest = true;
	}
	loss_expected += frag_count;
	loss_average_fragments = loss_average_fragments ? (loss_average_fragments * 7 + frag_count) / 8 : frag_count;
}

void FrameAssembler::StartWaitingForKey()
{
	waiting_for_key = true;
	keyframe_request_due = true;
	recovered_pending = true;
	missing_nack_ms.clear();

	// Only a key frame and what follows it is still useful
	auto first_key = pending.begin();
	while(first_key != pending.end() && !(first_key->second.header.flags & kVideoKey))
		++first_key;
	size_t dropped = static_cast<size_t>(std::distance(pending.begin(), first_key));
	stats.frames_dropped += dropped;
	lost_since_delivery += static_cast<uint32_t>(dropped);
	pending.erase(pending.begin(), first_key);
}

void FrameAssembler::Deliver()
{
	if(waiting_for_key)
	{
		auto key = pending.end();
		for(auto it = pending.begin(); it != pending.end(); ++it)
		{
			if(it->second.Complete() && (it->second.header.flags & kVideoKey))
				key = it; // keep the newest
		}
		if(key == pending.end())
			return;
		size_t dropped = static_cast<size_t>(std::distance(pending.begin(), key));
		stats.frames_dropped += dropped;
		lost_since_delivery += static_cast<uint32_t>(dropped);
		pending.erase(pending.begin(), key);
		next_seq = key->first;
		waiting_for_key = false;
		keyframe_request_due = false;
		missing_nack_ms.clear();
	}

	for(;;)
	{
		auto head = pending.find(next_seq);
		if(head != pending.end() && head->second.Complete())
		{
			Pending &p = head->second;
			AssembledFrame f;
			f.frame_seq = next_seq;
			f.key = (p.header.flags & kVideoKey) != 0;
			f.recovered = (p.header.flags & kVideoRecovered) != 0 || (recovered_pending && delivered_any);
			f.frames_lost = static_cast<uint32_t>(p.header.frames_lost) + lost_since_delivery;
			f.capture_ms = p.header.capture_ms;
			last_delivered_capture_ms = p.header.capture_ms;
			f.data = std::move(p.data);
			ready.push_back(std::move(f));
			pending.erase(head);
			missing_nack_ms.erase(next_seq);
			next_seq++;
			lost_since_delivery = 0;
			recovered_pending = false;
			delivered_any = true;
			stats.frames_delivered++;
			continue;
		}

		// The head is not ready. A complete key frame further ahead makes everything before it unnecessary.
		auto key = pending.end();
		for(auto it = pending.upper_bound(next_seq); it != pending.end(); ++it)
		{
			if(it->second.Complete() && (it->second.header.flags & kVideoKey))
				key = it;
		}
		if(key == pending.end())
			break;
		uint32_t skipped = key->first - next_seq;
		stats.frames_dropped += skipped;
		lost_since_delivery += skipped;
		recovered_pending = true;
		pending.erase(pending.begin(), key);
		next_seq = key->first;
		missing_nack_ms.clear();
	}
}

bool FrameAssembler::PopReady(AssembledFrame &frame)
{
	if(ready.empty())
		return false;
	frame = std::move(ready.front());
	ready.pop_front();
	return true;
}

void FrameAssembler::CollectNack(uint32_t seq, Pending &p, uint64_t now_ms, std::vector<NackEntry> &nacks)
{
	// Fragments are still coming in: give them a moment before calling the gaps lost
	if(now_ms - p.last_rx_ms < config.nack_delay_ms)
		return;
	if(p.last_nack_ms && now_ms - p.last_nack_ms < NackIntervalMs())
		return;
	NackEntry e;
	e.frame_seq = seq;
	size_t missing = p.header.frag_count - p.received_count;
	const size_t max_listed = 512;
	if(missing <= max_listed)
	{
		e.fragments.reserve(missing);
		for(uint32_t i = 0; i < p.header.frag_count; i++)
		{
			if(!p.received[i])
				e.fragments.push_back(static_cast<uint16_t>(i));
		}
	}
	// else: empty list = send the whole frame again
	stats.nack_fragments += missing;
	p.last_nack_ms = now_ms;
	nacks.push_back(std::move(e));
}

void FrameAssembler::Poll(uint64_t now_ms, std::vector<NackEntry> &nacks, bool &need_keyframe)
{
	nacks.clear();
	need_keyframe = false;

	// How much of the picture gets lost on the way, every two seconds once enough came to say
	if(loss_window_ms && now_ms - loss_window_ms >= 2000)
	{
		// A frame comes as a burst of fragments, and this may run between two of them. What is
		// still coming of a frame is not lost (yet): it counts in the next window, where it arrives.
		// Counted lost here, a clean link would measure up to a frame's worth of loss now and then,
		// and parity would be sent to a guest that loses nothing.
		uint32_t coming = 0;
		for(const auto &entry : pending)
		{
			const Pending &p = entry.second;
			if(!p.Complete() && p.last_rx_ms + config.nack_delay_ms > now_ms)
				coming += p.header.frag_count - p.received_count;
		}
		coming = std::min(coming, loss_expected);
		const uint32_t expected = loss_expected - coming;
		if(expected >= 200)
		{
			const uint32_t lost = loss_arrived >= expected ? 0 : expected - loss_arrived;
			const uint32_t now_permille = static_cast<uint32_t>(static_cast<uint64_t>(lost) * 1000 / expected);
			loss_permille = static_cast<uint16_t>(loss_measured ? (loss_permille * 3u + now_permille + 2) / 4 : now_permille);
			loss_measured = true;
			loss_measurements++;
			loss_expected = coming;
			loss_arrived = 0;
			loss_window_ms = now_ms;
		}
		else if(now_ms - loss_window_ms >= 8000)
		{
			// too little picture to tell
			loss_expected = coming;
			loss_arrived = 0;
			loss_window_ms = now_ms;
		}
	}

	if(!waiting_for_key && other_step_since_ms && other_step_last_ms - other_step_since_ms >= config.other_step_ms)
		StartWaitingForKey();
	if(!waiting_for_key && !pending.empty())
	{
		// The head frame blocks delivery. Is it still worth waiting for?
		auto head = pending.find(next_seq);
		uint64_t blocked_since = head != pending.end() ? head->second.first_ms : pending.begin()->second.first_ms;

		// How far the head is behind the newest frame, on the host's clock. If nothing of the
		// head arrived its time is unknown, but it is later than the last frame shown. After a
		// stall of the connection this is large at once, and nothing is requested again: by the
		// time all of it had been resent it would be stale.
		uint32_t newest_capture = pending.rbegin()->second.header.capture_ms;
		uint32_t head_capture = head != pending.end() ? head->second.header.capture_ms
			: (delivered_any ? last_delivered_capture_ms : pending.begin()->second.header.capture_ms);
		int32_t behind_ms = static_cast<int32_t>(newest_capture - head_capture);

		const uint32_t max_gap = 1024; // sanity limit, far beyond anything recoverable
		if(now_ms - blocked_since >= MaxWaitMs() || behind_ms > static_cast<int32_t>(MaxWaitMs())
			|| pending.rbegin()->first - next_seq > max_gap)
			StartWaitingForKey();
	}

	if(waiting_for_key)
	{
		if(keyframe_request_due || now_ms - last_keyframe_request_ms >= config.keyframe_interval_ms)
		{
			need_keyframe = true;
			keyframe_request_due = false;
			last_keyframe_request_ms = now_ms;
			stats.keyframe_requests++;
		}
		// A key frame that is partly here is the fastest way back to a picture
		for(auto &entry : pending)
		{
			if((entry.second.header.flags & kVideoKey) && !entry.second.Complete())
				CollectNack(entry.first, entry.second, now_ms, nacks);
		}
		return;
	}

	if(pending.empty())
		return;

	uint32_t highest = pending.rbegin()->first;
	for(uint32_t seq = next_seq; seq <= highest; seq++)
	{
		auto it = pending.find(seq);
		if(it != pending.end())
		{
			if(!it->second.Complete())
				CollectNack(seq, it->second, now_ms, nacks);
			continue;
		}
		// Nothing of this frame arrived, but a later frame did
		auto later = pending.upper_bound(seq);
		if(later == pending.end() || now_ms - later->second.first_ms < config.nack_delay_ms)
			continue;
		uint64_t &last = missing_nack_ms[seq];
		if(last && now_ms - last < NackIntervalMs())
			continue;
		last = now_ms;
		NackEntry e;
		e.frame_seq = seq;
		nacks.push_back(std::move(e));
		stats.nack_fragments++;
	}
}

} // namespace coplay
