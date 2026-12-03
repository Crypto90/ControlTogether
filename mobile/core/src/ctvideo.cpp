// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The picture's colours, read from its sequence parameter set (H.264 7.3.2.1.1, H.265 7.3.2.2 and
// their VUI, Annex E): whether it is HDR (PQ or HLG, as a PS5's H.265 HDR stream says), so that the
// apps tell the system's decoder and display what the picture is. Only what comes before the
// colour description is read; nothing here decodes a picture.

#include "ctmobile.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

/** Big-endian bits of an RBSP (the emulation prevention bytes taken out); reads past the end as 0 and says so. */
class Bits
{
	public:
		Bits(const uint8_t *data, size_t size)
		{
			rbsp.reserve(size);
			int zeros = 0;
			for(size_t i = 0; i < size; i++)
			{
				if(zeros >= 2 && data[i] == 3)
				{
					zeros = 0;
					continue;
				}
				zeros = data[i] == 0 ? zeros + 1 : 0;
				rbsp.push_back(data[i]);
			}
		}

		uint32_t U(int n)
		{
			uint32_t v = 0;
			for(int i = 0; i < n; i++)
			{
				v <<= 1;
				if(at < rbsp.size() * 8)
					v |= (rbsp[at >> 3] >> (7 - (at & 7))) & 1;
				else
					over = true;
				at++;
			}
			return v;
		}

		void Skip(size_t n)
		{
			at += n;
			if(at > rbsp.size() * 8)
				over = true;
		}

		uint32_t Ue()
		{
			int zeros = 0;
			while(U(1) == 0)
			{
				if(over || ++zeros > 31)
				{
					over = true;
					return 0;
				}
			}
			return zeros ? ((1u << zeros) - 1 + U(zeros)) : 0;
		}

		int32_t Se()
		{
			const uint32_t k = Ue();
			return (k & 1) ? static_cast<int32_t>((k + 1) / 2) : -static_cast<int32_t>(k / 2);
		}

		bool Over() const { return over; }

	private:
		std::vector<uint8_t> rbsp;
		size_t at = 0;
		bool over = false;
};

/**
 * The colour description at the start of the VUI (the same in both codecs), and for H.265 whether
 * its pictures are fields (field_seq_flag, after the chroma location both codecs have there).
 */
void Vui(Bits &b, ct_video_color &c, bool hevc)
{
	if(b.U(1)) // aspect_ratio_info_present_flag
	{
		if(b.U(8) == 255) // aspect_ratio_idc: Extended_SAR
			b.Skip(32);
	}
	if(b.U(1)) // overscan_info_present_flag
		b.Skip(1);
	if(b.U(1)) // video_signal_type_present_flag
	{
		b.Skip(3); // video_format
		c.full_range = static_cast<int>(b.U(1));
		if(b.U(1)) // colour_description_present_flag
		{
			c.primaries = static_cast<int>(b.U(8));
			c.transfer = static_cast<int>(b.U(8));
			c.matrix = static_cast<int>(b.U(8));
		}
	}
	if(!hevc)
		return;
	if(b.U(1)) // chroma_loc_info_present_flag
	{
		b.Ue();
		b.Ue();
	}
	b.Skip(1); // neutral_chroma_indication_flag
	if(b.U(1) && !b.Over()) // field_seq_flag
		c.interlaced = 1;
}

bool H264(Bits &b, ct_video_color &c)
{
	const uint32_t profile = b.U(8);
	b.Skip(16); // constraint flags, level_idc
	b.Ue(); // seq_parameter_set_id
	uint32_t chroma = 1;
	if(profile == 100 || profile == 110 || profile == 122 || profile == 244 || profile == 44 || profile == 83 || profile == 86
		|| profile == 118 || profile == 128 || profile == 138 || profile == 139 || profile == 134 || profile == 135)
	{
		chroma = b.Ue();
		if(chroma == 3)
			b.Skip(1); // separate_colour_plane_flag
		c.bit_depth = 8 + static_cast<int>(b.Ue());
		b.Ue(); // bit_depth_chroma_minus8
		b.Skip(1); // qpprime_y_zero_transform_bypass_flag
		if(b.U(1)) // seq_scaling_matrix_present_flag
		{
			for(int i = 0; i < (chroma != 3 ? 8 : 12); i++)
			{
				if(!b.U(1))
					continue;
				const int size = i < 6 ? 16 : 64;
				int last = 8, next = 8;
				for(int j = 0; j < size && !b.Over(); j++)
				{
					if(next != 0)
						next = (last + b.Se() + 256) % 256;
					last = next == 0 ? last : next;
				}
			}
		}
	}
	b.Ue(); // log2_max_frame_num_minus4
	const uint32_t poc = b.Ue();
	if(poc == 0)
		b.Ue();
	else if(poc == 1)
	{
		b.Skip(1);
		b.Se();
		b.Se();
		const uint32_t n = b.Ue();
		for(uint32_t i = 0; i < n && !b.Over(); i++)
			b.Se();
	}
	b.Ue(); // max_num_ref_frames
	b.Skip(1); // gaps_in_frame_num_value_allowed_flag
	b.Ue(); // pic_width_in_mbs_minus1
	b.Ue(); // pic_height_in_map_units_minus1
	if(!b.U(1)) // frame_mbs_only_flag: fields, or frames of field pairs (mb_adaptive_frame_field_flag)
	{
		c.interlaced = 1;
		b.Skip(1);
	}
	b.Skip(1); // direct_8x8_inference_flag
	if(b.U(1)) // frame_cropping_flag
	{
		for(int i = 0; i < 4; i++)
			b.Ue();
	}
	if(b.U(1)) // vui_parameters_present_flag
		Vui(b, c, false);
	return !b.Over();
}

bool H265(Bits &b, ct_video_color &c)
{
	b.Skip(4); // sps_video_parameter_set_id
	const uint32_t sub_layers = b.U(3); // sps_max_sub_layers_minus1
	b.Skip(1); // sps_temporal_id_nesting_flag
	// profile_tier_level(1, sps_max_sub_layers_minus1)
	b.Skip(96);
	bool profile_present[8] = {}, level_present[8] = {};
	for(uint32_t i = 0; i < sub_layers; i++)
	{
		profile_present[i] = b.U(1) != 0;
		level_present[i] = b.U(1) != 0;
	}
	if(sub_layers > 0)
		b.Skip(2 * (8 - sub_layers));
	for(uint32_t i = 0; i < sub_layers; i++)
	{
		if(profile_present[i])
			b.Skip(88);
		if(level_present[i])
			b.Skip(8);
	}
	b.Ue(); // sps_seq_parameter_set_id
	if(b.Ue() == 3) // chroma_format_idc
		b.Skip(1);
	b.Ue(); // pic_width_in_luma_samples
	b.Ue(); // pic_height_in_luma_samples
	if(b.U(1)) // conformance_window_flag
	{
		for(int i = 0; i < 4; i++)
			b.Ue();
	}
	c.bit_depth = 8 + static_cast<int>(b.Ue());
	b.Ue(); // bit_depth_chroma_minus8
	const uint32_t poc_lsb_bits = b.Ue() + 4;
	const bool ordering_all = b.U(1) != 0;
	for(uint32_t i = ordering_all ? 0 : sub_layers; i <= sub_layers; i++)
	{
		b.Ue();
		b.Ue();
		b.Ue();
	}
	for(int i = 0; i < 6; i++) // the coding and transform block sizes, the hierarchy depths
		b.Ue();
	if(b.U(1)) // scaling_list_enabled_flag
	{
		if(b.U(1)) // sps_scaling_list_data_present_flag: scaling_list_data()
		{
			for(int size = 0; size < 4; size++)
			{
				for(int matrix = 0; matrix < 6; matrix += size == 3 ? 3 : 1)
				{
					if(!b.U(1)) // scaling_list_pred_mode_flag
						b.Ue();
					else
					{
						const int coefs = size == 0 ? 16 : 64;
						if(size > 1)
							b.Se();
						for(int i = 0; i < coefs && !b.Over(); i++)
							b.Se();
					}
				}
			}
		}
	}
	b.Skip(2); // amp_enabled_flag, sample_adaptive_offset_enabled_flag
	if(b.U(1)) // pcm_enabled_flag
	{
		b.Skip(8);
		b.Ue();
		b.Ue();
		b.Skip(1);
	}
	// st_ref_pic_set(i) for each: a set predicted from the one before has an entry for each of its pictures and one more
	const uint32_t sets = b.Ue();
	if(sets > 64)
		return false;
	std::vector<uint32_t> pictures(sets, 0);
	for(uint32_t i = 0; i < sets && !b.Over(); i++)
	{
		if(i != 0 && b.U(1)) // inter_ref_pic_set_prediction_flag
		{
			b.Skip(1); // delta_rps_sign
			b.Ue(); // abs_delta_rps_minus1
			uint32_t kept = 0;
			for(uint32_t j = 0; j <= pictures[i - 1] && !b.Over(); j++)
			{
				const bool used = b.U(1) != 0;
				const bool use_delta = used || b.U(1) != 0;
				if(use_delta)
					kept++;
			}
			pictures[i] = kept;
		}
		else
		{
			const uint32_t negative = b.Ue();
			const uint32_t positive = b.Ue();
			if(negative > 16 || positive > 16)
				return false;
			for(uint32_t j = 0; j < negative + positive; j++)
			{
				b.Ue();
				b.Skip(1);
			}
			pictures[i] = negative + positive;
		}
	}
	if(b.U(1)) // long_term_ref_pics_present_flag
	{
		const uint32_t n = b.Ue();
		if(n > 32)
			return false;
		for(uint32_t i = 0; i < n; i++)
			b.Skip(poc_lsb_bits + 1);
	}
	b.Skip(2); // sps_temporal_mvp_enabled_flag, strong_intra_smoothing_enabled_flag
	if(b.U(1)) // vui_parameters_present_flag
		Vui(b, c, true);
	return !b.Over();
}

} // namespace

extern "C" int ct_video_color_read(int codec, const uint8_t *data, size_t size, ct_video_color *out)
{
	if(!data || !out)
		return 0;
	ct_video_color c{};
	c.primaries = c.transfer = c.matrix = 2; // "unspecified"
	c.bit_depth = 8;
	const bool hevc = codec != CT_CODEC_H264;
	// The SPS among the NAL units (Annex B)
	size_t i = 0, start = 0;
	bool found = false, ok = false;
	while(i + 3 <= size && !found)
	{
		if(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1)
		{
			start = i + 3;
			size_t end = start;
			while(end + 3 <= size && !(data[end] == 0 && data[end + 1] == 0 && (data[end + 2] == 1 || (data[end + 2] == 0 && end + 3 < size && data[end + 3] == 1))))
				end++;
			if(end + 3 > size)
				end = size;
			if(start < end)
			{
				const int type = hevc ? (data[start] >> 1) & 0x3f : data[start] & 0x1f;
				const size_t header = hevc ? 2 : 1;
				if(type == (hevc ? 33 : 7) && end - start > header)
				{
					Bits b(data + start + header, end - start - header);
					ok = hevc ? H265(b, c) : H264(b, c);
					found = true;
				}
			}
			i = end;
		}
		else
			i++;
	}
	if(!ok)
		return 0;
	c.hdr = (c.transfer == 16 || c.transfer == 18) ? 1 : 0;
	*out = c;
	return 1;
}
