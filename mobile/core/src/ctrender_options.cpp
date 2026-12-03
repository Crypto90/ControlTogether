// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The custom renderer settings' pages as the desktop has them (gui/src/qml/PlaceboSettingsDialog.qml,
// PlaceboColorMappingDialog.qml, gui/src/settings.cpp): their sections, words, choices, ranges,
// defaults and what each shows when, for both apps to draw the same pages from (ctrender.h,
// ct_render_options). Each value is what the desktop writes into its placebo_settings, applied with
// Custom (ctrender.cpp).

#include "ctrender.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#if defined(CTMOBILE_PLACEBO)
#include <libplacebo/options.h>
#endif

namespace {

struct Choice
{
	const char *label;
	const char *value;
};

enum class Kind { Choice, Toggle, Amount, Count, Note, Link, Open };

struct Row
{
	Kind kind;
	const char *key; // the option (a page's id for Open, the address for Link)
	const char *title;
	const char *text;
	const char *def; // as the desktop's getter reads it when nothing was written
	std::vector<Choice> choices;
	double from, to, step;
	int decimals;
	const char *when; // "key=a|b;other!=c": shown while each holds
	int gles;         // 1 only on OpenGL ES, -1 only elsewhere, 0 always
};

struct Group
{
	const char *title;
	const char *text;
	std::vector<Row> rows;
};

struct Section
{
	const char *title;
	std::vector<Group> groups;
};

struct Page
{
	const char *id;
	const char *title;
	std::vector<Section> sections;
};

Row Pick(const char *key, const char *title, const char *text, const char *def, std::vector<Choice> choices, const char *when = "")
{
	return { Kind::Choice, key, title, text, def, std::move(choices), 0, 0, 0, 0, when, 0 };
}

Row Toggle(const char *key, const char *title, const char *text, const char *def, const char *when = "")
{
	return { Kind::Toggle, key, title, text, def, {}, 0, 0, 0, 0, when, 0 };
}

Row Amount(const char *key, const char *title, const char *text, const char *def, double from, double to, double step, int decimals,
	const char *when = "")
{
	return { Kind::Amount, key, title, text, def, {}, from, to, step, decimals, when, 0 };
}

Row Count(const char *key, const char *title, const char *def, int from, int to, const char *when = "")
{
	return { Kind::Count, key, title, "", def, {}, static_cast<double>(from), static_cast<double>(to), 1, 0, when, 0 };
}

Row Note(const char *text, const char *when = "", int gles = 0)
{
	return { Kind::Note, "", "", text, "", {}, 0, 0, 0, 0, when, gles };
}

const std::vector<Choice> kUpscalers = { { "Custom", "none" }, { "Nearest", "nearest" }, { "Bilinear", "bilinear" },
	{ "Oversample", "oversample" }, { "Bicubic", "bicubic" }, { "Gaussian", "gaussian" }, { "Catmull-Rom", "catmull_rom" },
	{ "Lanczos", "lanczos" }, { "EwaLanczos", "ewa_lanczos" }, { "EwaLanczosSharp", "ewa_lanczossharp" },
	{ "EwaLanczosSharpest", "ewa_lanczos4sharpest" }, { "FSR", "fsr" }, { "FSRCNNX x2 8-0-4-1", "fsrcnnx_x2_8_0_4_1" },
	{ "FSRCNNX x2 16-0-4-1", "fsrcnnx_x2_16_0_4_1" } };
const std::vector<Choice> kPlaneUpscalers = { { "Same as the upscaler", "none" }, { "Nearest", "nearest" },
	{ "Bilinear", "bilinear" }, { "Oversample", "oversample" }, { "Bicubic", "bicubic" }, { "Gaussian", "gaussian" },
	{ "Catmull-Rom", "catmull_rom" }, { "Lanczos", "lanczos" }, { "EwaLanczos", "ewa_lanczos" },
	{ "EwaLanczosSharp", "ewa_lanczossharp" }, { "EwaLanczosSharpest", "ewa_lanczos4sharpest" } };
const std::vector<Choice> kDownscalers = { { "Custom", "none" }, { "Box", "box" }, { "Hermite", "hermite" },
	{ "Bilinear", "bilinear" }, { "Bicubic", "bicubic" }, { "Gaussian", "gaussian" }, { "Catmull-Rom", "catmull_rom" },
	{ "Mitchell", "mitchell" }, { "Lanczos", "lanczos" } };
const std::vector<Choice> kPlaneDownscalers = { { "Same as the downscaler", "none" }, { "Box", "box" }, { "Hermite", "hermite" },
	{ "Bilinear", "bilinear" }, { "Bicubic", "bicubic" }, { "Gaussian", "gaussian" }, { "Catmull-Rom", "catmull_rom" },
	{ "Mitchell", "mitchell" }, { "Lanczos", "lanczos" } };

const std::vector<Page> &Pages()
{
	static const std::vector<Page> pages = {
		{ "renderer", "Renderer", {
			{ "General", {
				{ "Renderer", "The picture goes through libplacebo. This is for fine-tuning: for most screens the quality presets in Settings › Picture are right.", {
					{ Kind::Link, "https://libplacebo.org/options/", "Documentation", "What every option does, on the libplacebo website.", "", {}, 0, 0, 0, 0, "", 0 },
				} },
			} },
			{ "Scaling", {
				{ "Scaling", "How the picture is made larger or smaller for your screen.", {
					Pick("upscaler", "Upscaler", "Makes the picture larger.", "ewa_lanczossharp", kUpscalers),
					Pick("plane_upscaler", "Plane upscaler", "For the colour planes.", "none", kPlaneUpscalers),
					Pick("downscaler", "Downscaler", "Makes the picture smaller.", "hermite", kDownscalers),
					Pick("plane_downscaler", "Plane downscaler", "For the colour planes.", "none", kPlaneDownscalers),
					Amount("antiringing_strength", "Anti-ringing strength", "Less of a halo around sharp edges.", "0.00", 0.0, 1.0, 0.01, 2),
				} },
			} },
			{ "Deinterlacing", {
				{ "Deinterlacing", "Only for interlaced video.", {
					Toggle("deinterlace", "Deinterlace", "", "no"),
					Pick("deinterlace_preset", "Preset", "", "default", { { "Default", "default" } }, "deinterlace=yes"),
					Pick("deinterlace_algo", "Algorithm", "", "yadif",
						{ { "Weave", "weave" }, { "Bob", "bob" }, { "Yadif", "yadif" }, { "Bwdif", "bwdif" } }, "deinterlace=yes"),
					Toggle("deinterlace_skip_spatial", "Skip the spatial check", "", "no", "deinterlace=yes"),
				} },
			} },
			{ "Debanding", {
				{ "Debanding", "Smooths out the steps that compression leaves in colour gradients.", {
					Toggle("deband", "Deband", "", "yes"),
					Pick("deband_preset", "Preset", "", "", { { "Custom", "" }, { "Default", "default" } }, "deband=yes"),
					Count("deband_iterations", "Iterations", "1", 0, 16, "deband=yes;deband_preset="),
					Amount("deband_threshold", "Threshold", "", "3.0", 0.0, 1000.0, 0.1, 1, "deband=yes;deband_preset="),
					Amount("deband_radius", "Radius", "", "16.0", 0.0, 1000.0, 0.1, 1, "deband=yes;deband_preset="),
					Amount("deband_grain", "Grain", "", "4.0", 0.0, 1000.0, 0.1, 1, "deband=yes;deband_preset="),
				} },
			} },
			{ "Sigmoidization", {
				{ "Sigmoidization", "Less ringing around edges when the picture is made larger.", {
					Toggle("sigmoid", "Sigmoidize", "", "yes"),
					Pick("sigmoid_preset", "Preset", "", "", { { "Custom", "" }, { "Default", "default" } }, "sigmoid=yes"),
					Amount("sigmoid_center", "Centre", "", "0.75", 0.0, 1.0, 0.01, 2, "sigmoid=yes;sigmoid_preset="),
					Amount("sigmoid_slope", "Slope", "", "6.5", 1.0, 20.0, 0.1, 1, "sigmoid=yes;sigmoid_preset="),
				} },
			} },
			// On the phones the colours have their place in Settings › Picture (one place for each thing)
			{ "Colour", {
				{ "Colour", "Brightness, contrast, saturation, hue, gamma and temperature of the picture.", {
					Note("On this device they are in Settings › Picture › Colour, and count with every quality preset."),
				} },
			} },
			{ "Peak detection", {
				{ "Peak detection", "Measures how bright each scene is, for HDR tone mapping.", {
					Note("This device draws with OpenGL ES, where libplacebo has no compute shaders to measure with: the peak is not measured here.", "", 1),
					Toggle("peak_detect", "Detect the HDR peak", "", "yes"),
					Pick("peak_detect_preset", "Preset", "", "",
						{ { "Custom", "" }, { "Default", "default" }, { "High quality", "high_quality" } }, "peak_detect=yes"),
					Amount("peak_smoothing_period", "Smoothing period", "", "20.0", 0.0, 1000.0, 0.1, 1, "peak_detect=yes;peak_detect_preset="),
					Amount("scene_threshold_low", "Scene threshold, low", "", "1.0", 0.0, 100.0, 0.1, 1, "peak_detect=yes;peak_detect_preset="),
					Amount("scene_threshold_high", "Scene threshold, high", "", "3.0", 0.0, 100.0, 0.1, 1, "peak_detect=yes;peak_detect_preset="),
					Amount("peak_percentile", "Peak percentile", "", "100.000", 0.0, 100.0, 0.001, 3, "peak_detect=yes;peak_detect_preset="),
					Amount("black_cutoff", "Black cutoff", "", "1.0", 0.0, 100.0, 0.1, 1, "peak_detect=yes;peak_detect_preset="),
					Toggle("allow_delayed_peak", "Allow a delayed peak", "Uses the peak one frame late.", "no", "peak_detect=yes;peak_detect_preset="),
				} },
			} },
			{ "Colour mapping", {
				{ "Colour mapping", "Fits the colours and the brightness to your screen.", {
					Toggle("color_map", "Map the colours", "", "yes"),
					Pick("color_map_preset", "Preset", "", "",
						{ { "Custom", "" }, { "Default", "default" }, { "High quality", "high_quality" } }, "color_map=yes"),
					{ Kind::Open, "colour_mapping", "Custom colour mapping", "Gamut and tone mapping, in a page of their own.", "", {}, 0, 0, 0, 0,
						"color_map=yes;color_map_preset=", 0 },
				} },
			} },
		} },
		{ "colour_mapping", "Colour mapping", {
			{ "Gamut mapping", {
				{ "Gamut mapping", "What happens to colours outside the range your screen can show.", {
					Pick("gamut_mapping", "Method", "", "perceptual",
						{ { "Clip", "clip" }, { "Perceptual", "perceptual" }, { "Soft clip", "softclip" }, { "Relative", "relative" },
							{ "Saturation", "saturation" }, { "Absolute", "absolute" }, { "Desaturate", "desaturate" }, { "Darken", "darken" },
							{ "Highlight", "highlight" }, { "Linear", "linear" } }),
					Amount("perceptual_deadzone", "Perceptual deadzone", "", "0.30", 0.0, 1.0, 0.01, 2, "gamut_mapping=perceptual"),
					Amount("perceptual_strength", "Perceptual strength", "", "0.80", 0.0, 1.0, 0.01, 2, "gamut_mapping=perceptual"),
					Amount("colorimetric_gamma", "Colorimetric gamma", "", "1.80", 0.0, 10.0, 0.01, 2, "gamut_mapping=relative|absolute|darken"),
					Amount("softclip_knee", "Soft clip knee", "", "0.70", 0.0, 1.0, 0.01, 2, "gamut_mapping=perceptual|softclip"),
					Amount("softclip_desat", "Soft clip desaturation", "", "0.35", 0.0, 1.0, 0.01, 2, "gamut_mapping=softclip"),
				} },
			} },
			{ "Gamut fine-tuning", {
				{ "Gamut fine-tuning", "The steps of the 3D lookup tables, and how they are read.", {
					Count("lut3d_size_I", "3D LUT size, intensity", "48", 0, 1024),
					Count("lut3d_size_C", "3D LUT size, chroma", "32", 0, 1024),
					Count("lut3d_size_h", "3D LUT size, hue", "256", 0, 1024),
					Toggle("lut3d_tricubic", "Tricubic 3D LUTs", "Smoother lookups in the 3D LUTs.", "no"),
					Toggle("gamut_expansion", "Gamut expansion", "Stretches the colours to a wider gamut where the screen has one.", "no"),
				} },
			} },
			{ "Tone mapping", {
				{ "Tone mapping", "How HDR brightness is fitted to this screen.", {
					Pick("tone_mapping", "Method", "", "spline",
						{ { "Clip", "clip" }, { "Spline", "spline" }, { "ST 2094-40", "st2094-40" }, { "ST 2094-10", "st2094-10" },
							{ "BT.2390", "bt2390" }, { "BT.2446a", "bt2446a" }, { "Reinhard", "reinhard" }, { "Mobius", "mobius" },
							{ "Hable", "hable" }, { "Gamma", "gamma" }, { "Linear", "linear" }, { "Linear light", "linearlight" } }),
					Amount("knee_adaptation", "Knee adaptation", "", "0.40", 0.0, 1.0, 0.01, 2, "tone_mapping=spline|st2094-40|st2094-10"),
					Amount("knee_minimum", "Knee minimum", "", "0.10", 0.0, 0.5, 0.01, 2, "tone_mapping=spline|st2094-40|st2094-10"),
					Amount("knee_maximum", "Knee maximum", "", "0.80", 0.5, 1.0, 0.01, 2, "tone_mapping=spline|st2094-40|st2094-10"),
					Amount("knee_default", "Knee default", "", "0.40", 0.0, 1.0, 0.01, 2),
					Amount("knee_offset", "Knee offset", "", "1.00", 0.5, 2.0, 0.01, 2, "tone_mapping=bt2390"),
				} },
			} },
			{ "Tone curve", {
				{ "Tone curve", "The shape of the curve, for the tone mapping method chosen.", {
					Amount("slope_tuning", "Slope tuning", "", "1.5", 0.0, 10.0, 0.1, 1, "tone_mapping=spline"),
					Amount("slope_offset", "Slope offset", "", "0.20", 0.0, 1.0, 0.01, 2, "tone_mapping=spline"),
					Amount("spline_contrast", "Spline contrast", "", "0.50", 0.0, 1.5, 0.01, 2, "tone_mapping=spline"),
					Amount("reinhard_contrast", "Reinhard contrast", "", "0.50", 0.0, 1.0, 0.01, 2, "tone_mapping=reinhard"),
					Amount("linear_knee", "Linear knee", "", "0.30", 0.0, 1.0, 0.01, 2, "tone_mapping=mobius|gamma"),
					Amount("exposure", "Exposure", "", "1.0", 0.0, 10.0, 0.1, 1, "tone_mapping=linear|linearlight"),
					Note("Nothing to set here for this tone mapping method. Spline, Reinhard, Mobius, Gamma and the linear ones have a curve to tune.",
						"tone_mapping!=spline|reinhard|mobius|gamma|linear|linearlight"),
				} },
			} },
			{ "Tone fine-tuning", {
				{ "Tone fine-tuning", "Metadata, inverse mapping and contrast.", {
					Toggle("inverse_tone_mapping", "Inverse tone mapping", "Stretches SDR pictures towards HDR, where the method can.", "no"),
					Pick("tone_map_metadata", "Metadata", "Which HDR metadata to go by.", "any",
						{ { "Any", "any" }, { "None", "none" }, { "HDR10", "hdr10" }, { "HDR10+", "hdr10plus" }, { "CIE Y", "cie_y" } }),
					Count("tone_lut_size", "Tone LUT size", "256", 0, 4096),
					Amount("contrast_recovery", "Contrast recovery", "", "0.00", 0.0, 2.0, 0.01, 2),
					Amount("contrast_smoothness", "Contrast smoothness", "", "3.5", 1.0, 32.0, 0.1, 1),
				} },
			} },
		} },
	};
	return pages;
}

/** What the desktop writes when it first starts (settings.cpp's InitializePlaceboSettings): Custom's own start. */
const std::vector<Choice> kSeed = { { "upscaler", "ewa_lanczos" }, { "deinterlace", "no" }, { "deinterlace_preset", "default" },
	{ "deinterlace_algo", "yadif" }, { "deinterlace_skip_spatial", "no" }, { "deband", "yes" },
	{ "peak_detect_preset", "high_quality" }, { "color_map_preset", "high_quality" }, { "contrast_recovery", "0.3" },
	{ "peak_percentile", "99.995" } };

void Add(std::string &out, const char *s)
{
	out += '"';
	for(const char *p = s; *p; p++)
	{
		if(*p == '"' || *p == '\\')
			out += '\\';
		out += *p;
	}
	out += '"';
}

void Add(std::string &out, const char *name, const char *value)
{
	Add(out, name);
	out += ':';
	Add(out, value);
}

const char *KindName(Kind k)
{
	switch(k)
	{
		case Kind::Choice: return "choice";
		case Kind::Toggle: return "toggle";
		case Kind::Amount: return "amount";
		case Kind::Count: return "count";
		case Kind::Note: return "note";
		case Kind::Link: return "link";
		case Kind::Open: return "open";
	}
	return "note";
}

std::string Json(bool gles)
{
	std::string out = "{\"seed\":{";
	for(size_t i = 0; i < kSeed.size(); i++)
	{
		if(i)
			out += ',';
		Add(out, kSeed[i].label, kSeed[i].value);
	}
	out += "},\"pages\":[";
	bool first_page = true;
	for(const Page &page : Pages())
	{
		out += first_page ? "{" : ",{";
		first_page = false;
		Add(out, "id", page.id);
		out += ',';
		Add(out, "title", page.title);
		out += ",\"sections\":[";
		for(size_t s = 0; s < page.sections.size(); s++)
		{
			out += s ? ",{" : "{";
			Add(out, "title", page.sections[s].title);
			out += ",\"groups\":[";
			for(size_t g = 0; g < page.sections[s].groups.size(); g++)
			{
				const Group &group = page.sections[s].groups[g];
				out += g ? ",{" : "{";
				Add(out, "title", group.title);
				out += ',';
				Add(out, "text", group.text);
				out += ",\"rows\":[";
				bool first_row = true;
				for(const Row &row : group.rows)
				{
					if((row.gles > 0 && !gles) || (row.gles < 0 && gles))
						continue;
					out += first_row ? "{" : ",{";
					first_row = false;
					Add(out, "kind", KindName(row.kind));
					out += ',';
					Add(out, "key", row.key);
					out += ',';
					Add(out, "title", row.title);
					out += ',';
					Add(out, "text", row.text);
					out += ',';
					Add(out, "default", row.def);
					out += ',';
					Add(out, "when", row.when);
					if(row.kind == Kind::Choice)
					{
						out += ",\"choices\":[";
						for(size_t c = 0; c < row.choices.size(); c++)
						{
							out += c ? ",[" : "[";
							Add(out, row.choices[c].label);
							out += ',';
							Add(out, row.choices[c].value);
							out += ']';
						}
						out += ']';
					}
					if(row.kind == Kind::Amount || row.kind == Kind::Count)
					{
						char numbers[160];
						std::snprintf(numbers, sizeof(numbers), ",\"from\":%.6g,\"to\":%.6g,\"step\":%.6g,\"decimals\":%d", row.from, row.to,
							row.step, row.decimals);
						out += numbers;
					}
					out += '}';
				}
				out += "]}";
			}
			out += "]}";
		}
		out += "]}";
	}
	out += "]}";
	return out;
}

} // namespace

extern "C" const char *ct_render_options(int gles)
{
	static const std::string with_gles = Json(true), without = Json(false);
	return gles ? with_gles.c_str() : without.c_str();
}

extern "C" int ct_render_options_verify(char *why, size_t size)
{
	auto fail = [&](const std::string &text) {
		if(why && size)
			std::snprintf(why, size, "%s", text.c_str());
		return 0;
	};
#if defined(CTMOBILE_PLACEBO)
	pl_options opts = pl_options_alloc(nullptr);
	if(!opts)
		return fail("no pl_options");
	int checked = 0;
	auto take = [&](const char *key, const char *value) {
		checked++;
		return pl_options_set_str(opts, key, value);
	};
	bool ok = true;
	std::string bad;
	for(const Choice &c : kSeed)
	{
		if(!take(c.label, c.value))
		{
			ok = false;
			bad += std::string(bad.empty() ? "" : ", ") + c.label + "=" + c.value;
		}
	}
	for(const Page &page : Pages())
		for(const Section &section : page.sections)
			for(const Group &group : section.groups)
				for(const Row &row : group.rows)
				{
					if(row.kind == Kind::Note || row.kind == Kind::Link || row.kind == Kind::Open)
						continue;
					std::vector<std::string> values = { row.def };
					if(row.kind == Kind::Toggle)
						values = { "yes", "no" };
					for(const Choice &c : row.choices)
						values.push_back(c.value);
					if(row.kind == Kind::Amount || row.kind == Kind::Count)
					{
						char v[64];
						std::snprintf(v, sizeof(v), "%.*f", row.decimals, row.from);
						values.push_back(v);
						std::snprintf(v, sizeof(v), "%.*f", row.decimals, row.to);
						values.push_back(v);
					}
					for(const std::string &v : values)
					{
						// An empty preset is the desktop's Custom: the key left out, nothing to take
						if(v.empty() && row.kind == Kind::Choice)
							continue;
						// The spatial shaders are the renderer's own, not libplacebo's options
						if(v.rfind("fsr", 0) == 0)
							continue;
						// The desktop offers Box among the downscalers, which libplacebo 7.387 no longer
						// knows: refused there as here (said in the log), its default kept
						if(v == "box")
							continue;
						if(!take(row.key, v.c_str()))
						{
							ok = false;
							bad += std::string(bad.empty() ? "" : ", ") + row.key + "=" + v;
						}
					}
				}
	pl_options_free(&opts);
	if(!ok)
		return fail("libplacebo refuses " + bad);
	if(why && size)
		std::snprintf(why, size, "%d values taken", checked);
	return checked;
#else
	return fail("no libplacebo in this build");
#endif
}
