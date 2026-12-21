// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' look packs (include/ctlooks.h): a tiny made-up pack, built here, checked and
// installed as the desktop does it, and the packs the desktop refuses refused with its words. No
// real look's content is in here.

#include "ctlooks.h"
#include "ctmobile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static int failures = 0;

#define CHECK(cond) do { if(!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

static std::string B64(const std::vector<uint8_t> &d)
{
	static const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	size_t i = 0;
	for(; i + 2 < d.size(); i += 3)
	{
		const uint32_t v = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2];
		out += a[v >> 18]; out += a[(v >> 12) & 63]; out += a[(v >> 6) & 63]; out += a[v & 63];
	}
	if(d.size() - i == 1)
	{
		const uint32_t v = d[i] << 16;
		out += a[v >> 18]; out += a[(v >> 12) & 63]; out += "==";
	}
	else if(d.size() - i == 2)
	{
		const uint32_t v = (d[i] << 16) | (d[i + 1] << 8);
		out += a[v >> 18]; out += a[(v >> 12) & 63]; out += a[(v >> 6) & 63]; out += '=';
	}
	return out;
}

/** The start of a PNG: its signature and IHDR with this size (enough for the checks). */
static std::vector<uint8_t> Png(int w, int h)
{
	std::vector<uint8_t> d = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };
	for(int v : { w, h })
	{
		d.push_back(static_cast<uint8_t>(v >> 24));
		d.push_back(static_cast<uint8_t>(v >> 16));
		d.push_back(static_cast<uint8_t>(v >> 8));
		d.push_back(static_cast<uint8_t>(v));
	}
	for(uint8_t b : { 8, 6, 0, 0, 0, 0, 0, 0, 0 })
		d.push_back(b);
	return d;
}

/** The start of a JPEG: SOI, an APP0, then a baseline frame of this size. */
static std::vector<uint8_t> Jpeg(int w, int h)
{
	std::vector<uint8_t> d = { 0xff, 0xd8, 0xff, 0xe0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0,
		0xff, 0xc0, 0, 17, 8, static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h), static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w), 3,
		1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1, 0xff, 0xd9 };
	return d;
}

static std::vector<uint8_t> Bytes(const char *start, size_t total)
{
	std::vector<uint8_t> d(total, 0x55);
	memcpy(d.data(), start, strlen(start));
	return d;
}

struct Builder
{
	std::string head = "\"psrptpack\":1,\"id\":\"test-look\",\"name\":\"  Test   Look \",\"author\":\"Tester\",\"version\":\"1.2\","
		"\"description\":\"Made up for the test.\",\"colors\":{\"accent\":\"#FF2BD6\",\"ground\":\"#05010f\",\"later\":\"#000000\"},"
		"\"alerts\":{\"entrance\":\"pop\",\"particles\":\"petals\",\"skin\":{\"layout\":\"plaque\"}},"
		"\"typeface\":{\"scenes\":true,\"case\":\"upper\"},\"licensee\":\"0123456789abcdef\",\"licence\":\"For \\u0007the test\\nonly.\"";
	std::vector<std::pair<std::string, std::vector<uint8_t>>> files;

	std::string Text() const
	{
		std::string t = "{" + head + ",\"files\":{";
		for(size_t i = 0; i < files.size(); i++)
			t += (i ? "," : "") + std::string("\"") + files[i].first + "\":\"" + B64(files[i].second) + "\"";
		return t + "}}";
	}
};

static Builder Good()
{
	Builder b;
	b.files = {
		{ "background.png", Png(1920, 1080) },
		{ "preview.jpg", Jpeg(640, 360) },
		{ "music-brb.flac", Bytes("fLaC", 4000) },
		{ "alert-follow.ogg", Bytes("OggS", 3000) },
		{ "alert-raid.mp3", Bytes("ID3", 3000) },
		{ "skin-frame.png", Png(256, 128) },
		{ "skin-decor-1.png", Png(300, 150) },
		{ "skin-font.ttf", Bytes(std::string("\x00\x01\x00\x00", 4).c_str(), 64) },
		{ "skin-font-licence.txt", Bytes("SIL Open Font License", 64) },
	};
	// The ttf's first bytes are zeros: put them in by hand
	b.files[7].second[0] = 0; b.files[7].second[1] = 1; b.files[7].second[2] = 0; b.files[7].second[3] = 0;
	return b;
}

static std::string Why(const Builder &b)
{
	const std::string t = b.Text();
	char why[256] = "";
	const int ok = ct_look_check(reinterpret_cast<const uint8_t *>(t.data()), t.size(), why, sizeof(why));
	return ok ? std::string() : std::string(why);
}

int main()
{
	char dir[] = "/tmp/ctlooks-XXXXXX";
	CHECK(mkdtemp(dir) != nullptr);
	const std::string folder = std::string(dir) + "/looks";

	// A good pack installs, and lists as the pages need it
	{
		const Builder b = Good();
		CHECK(Why(b).empty());
		const std::string t = b.Text();
		std::vector<char> meta(64 * 1024);
		char why[256] = "";
		CHECK(ct_look_install(reinterpret_cast<const uint8_t *>(t.data()), t.size(), folder.c_str(), nullptr, meta.data(), meta.size(), why, sizeof(why)) == 1);
		const std::string m = meta.data();
		CHECK(m.find("\"id\":\"test-look\"") != std::string::npos);
		CHECK(m.find("\"name\":\"Test Look\"") != std::string::npos); // simplified
		CHECK(m.find("\"accent\":\"#ff2bd6\"") != std::string::npos); // lower case
		CHECK(m.find("later") == std::string::npos); // a role of a later version left out
		CHECK(m.find("\"licensee\":\"0123456789abcdef\"") != std::string::npos);
		CHECK(m.find("\"licence\":\"For the test\\nonly.\"") != std::string::npos); // control characters gone
		CHECK(m.find("\"background.png\":{\"size\":33,\"w\":1920,\"h\":1080}") != std::string::npos);
		CHECK(m.find("\"preview.jpg\"") != std::string::npos && m.find("\"w\":640,\"h\":360") != std::string::npos);
		CHECK(m.find("\"skin-decor-1.png\":{\"size\":33,\"w\":300,\"h\":150}") != std::string::npos);
		CHECK(m.find("\"skin-font.ttf\"") != std::string::npos);
		CHECK(m.find("\"entrance\":\"pop\"") != std::string::npos);
		struct stat st;
		CHECK(stat((folder + "/test-look/background.png").c_str(), &st) == 0 && st.st_size == 33);
		CHECK(stat((folder + "/test-look/pack.json").c_str(), &st) == 0);
		const size_t need = ct_looks_installed(folder.c_str(), nullptr, 0);
		std::vector<char> all(need + 1);
		CHECK(ct_looks_installed(folder.c_str(), all.data(), all.size()) == need);
		CHECK(std::string(all.data()).rfind("{\"test-look\":{", 0) == 0);
		// Too small a buffer: nothing written, the length told
		char small[8] = "x";
		CHECK(ct_looks_installed(folder.c_str(), small, sizeof(small)) == need && small[0] == 0);
	}
	// A newer one replaces it; a font without its licence is left out
	{
		Builder b = Good();
		b.head.replace(b.head.find("\"1.2\""), 5, "\"1.3\"");
		b.files.pop_back();
		const std::string t = b.Text();
		std::vector<char> meta(64 * 1024);
		char why[256] = "";
		CHECK(ct_look_install(reinterpret_cast<const uint8_t *>(t.data()), t.size(), folder.c_str(), nullptr, meta.data(), meta.size(), why, sizeof(why)) == 1);
		const std::string m = meta.data();
		CHECK(m.find("\"version\":\"1.3\"") != std::string::npos);
		CHECK(m.find("skin-font") == std::string::npos);
		struct stat st;
		CHECK(stat((folder + "/test-look/skin-font.ttf").c_str(), &st) != 0);
	}
	// Which part of its picture stands upright: kept, put back into its range, or no word on it; never a reason to refuse
	{
		auto upright = [&](const char *said) {
			Builder b = Good();
			b.head += std::string(",\"upright\":") + said;
			const std::string t = b.Text();
			std::vector<char> meta(64 * 1024);
			char why[256] = "";
			CHECK(ct_look_install(reinterpret_cast<const uint8_t *>(t.data()), t.size(), folder.c_str(), nullptr, meta.data(), meta.size(), why, sizeof(why)) == 1);
			std::vector<char> all(64 * 1024);
			ct_looks_installed(folder.c_str(), all.data(), all.size());
			const std::string m = all.data();
			CHECK(m.find(meta.data()) != std::string::npos);
			const size_t at = m.find("\"upright\":");
			return at == std::string::npos ? std::string() : m.substr(at + 10, m.find('}', at) - at - 9);
		};
		CHECK(upright("{\"x\":0.625,\"top\":true,\"more\":1}") == "{\"x\":0.625,\"top\":true}");
		CHECK(upright("{\"x\":0.25}") == "{\"x\":0.25,\"top\":false}");
		CHECK(upright("{\"x\":7,\"top\":1}") == "{\"x\":1,\"top\":false}");
		CHECK(upright("{\"x\":-2}") == "{\"x\":0,\"top\":false}");
		CHECK(upright("{\"x\":\"0.5\",\"top\":true}").empty());
		CHECK(upright("{\"top\":true}").empty());
		CHECK(upright("[0.5]").empty());
		CHECK(upright("null").empty());
	}
	// The look asked for, or nothing: another id is refused before anything is written
	{
		const std::string t = Good().Text();
		std::vector<char> meta(64 * 1024);
		char why[256] = "";
		CHECK(ct_look_install(reinterpret_cast<const uint8_t *>(t.data()), t.size(), folder.c_str(), "other-look", meta.data(), meta.size(), why, sizeof(why)) == 0);
		CHECK(std::string(why) == "The look that came is not the one asked for.");
		struct stat st;
		CHECK(stat((folder + "/other-look").c_str(), &st) != 0);
		CHECK(ct_look_install(reinterpret_cast<const uint8_t *>(t.data()), t.size(), folder.c_str(), "test-look", meta.data(), meta.size(), why, sizeof(why)) == 1);
	}
	// What the desktop refuses, with its words
	{
		Builder b = Good();
		b.files.push_back({ "script.js", Bytes("x", 4) });
		CHECK(Why(b) == "The pack has a file it may not have: script.js");
	}
	{
		Builder b = Good();
		b.files.push_back({ "background.jpg", Jpeg(1920, 1080) });
		CHECK(Why(b) == "The pack has background twice.");
	}
	{
		Builder b = Good();
		b.files[3].second = Bytes("RIFF", 100);
		CHECK(Why(b) == "The pack's sound alert-follow.ogg is not that kind of file.");
	}
	{
		Builder b = Good();
		b.files[3].second = Bytes("OggS", 2 * 1024 * 1024 + 1);
		CHECK(Why(b) == "The pack's file alert-follow.ogg is too large.");
	}
	{
		Builder b = Good();
		b.files[0].second = Png(200, 100);
		CHECK(Why(b) == "The pack's picture background.png cannot be shown.");
	}
	{
		Builder b = Good();
		b.files[1].second = Png(640, 360); // a PNG named .jpg
		CHECK(Why(b) == "The pack's picture preview.jpg cannot be shown.");
	}
	{
		Builder b = Good();
		b.files[5].second = Png(3000, 100);
		CHECK(Why(b) == "The pack's picture skin-frame.png cannot be shown, or is larger than 2560 × 2560.");
	}
	{
		Builder b = Good();
		b.files[5].second = Jpeg(100, 100);
		CHECK(Why(b) == "The pack's picture skin-frame.png is not what its name says.");
	}
	{
		Builder b = Good();
		b.files[7].second = Bytes("wOFF", 64);
		CHECK(Why(b) == "The pack's font skin-font.ttf is not a font.");
	}
	{
		Builder b = Good();
		std::vector<uint8_t> bad = { 'o', 'k', 0xc3, 0x28 };
		b.files[8].second = bad;
		CHECK(Why(b) == "The pack's file skin-font-licence.txt is not text.");
	}
	{
		Builder b = Good();
		b.head.replace(b.head.find("#FF2BD6"), 7, "#FF2BD");
		CHECK(Why(b) == "The pack's colour \"accent\" is not #rrggbb.");
	}
	{
		Builder b = Good();
		b.head.replace(b.head.find("\"test-look\""), 11, "\"Test_Look\"");
		CHECK(Why(b) == "The pack has no valid id.");
	}
	{
		Builder b = Good();
		b.head.replace(b.head.find("\"psrptpack\":1"), 13, "\"psrptpack\":2");
		CHECK(Why(b) == "This pack is for a newer version of the app.");
	}
	{
		Builder b = Good();
		b.head.replace(b.head.find("\"  Test   Look \""), 16, "\"\"");
		CHECK(Why(b) == "The pack's \"name\" is missing or too long.");
	}
	{
		Builder b = Good();
		std::string t = b.Text();
		t[t.find("\"background.png\":\"") + 20] = '*';
		char why[256] = "";
		CHECK(ct_look_check(reinterpret_cast<const uint8_t *>(t.data()), t.size(), why, sizeof(why)) == 0);
		CHECK(std::string(why) == "The pack's file background.png is damaged.");
	}
	{
		const char *junk = "{\"not\":\"a pack\"}";
		char why[256] = "";
		CHECK(ct_look_check(reinterpret_cast<const uint8_t *>(junk), strlen(junk), why, sizeof(why)) == 0);
		CHECK(std::string(why) == "This is not a ControlTogether pack (.psrptpack).");
		const char *broken = "{\"psrptpack\":1,";
		CHECK(ct_look_check(reinterpret_cast<const uint8_t *>(broken), strlen(broken), why, sizeof(why)) == 0);
		CHECK(std::string(why) == "This is not a ControlTogether pack (.psrptpack).");
	}
	// Removing: only an id, only once
	CHECK(ct_look_remove(folder.c_str(), "../looks") == 0);
	CHECK(ct_look_remove(folder.c_str(), "test-look") == 1);
	CHECK(ct_look_remove(folder.c_str(), "test-look") == 0);
	{
		char all[16] = "";
		CHECK(ct_looks_installed(folder.c_str(), all, sizeof(all)) == 2 && std::string(all) == "{}");
	}
	// Proofs: none of these is one; the day they are needed is the desktop's
	{
		uint8_t seed[32] = { 1 };
		char ids[64] = "x";
		CHECK(ct_looks_proven("psrpt-o1.nothing\nnot a proof", seed, ids, sizeof(ids)) == 0 && ids[0] == 0);
		const int needed = ct_looks_proofs_needed();
		CHECK(needed == 0 || needed == 1);
	}
	rmdir((folder).c_str());
	rmdir(dir);
	if(failures)
	{
		fprintf(stderr, "ctlooks-test: %d failed\n", failures);
		return 1;
	}
	printf("ctlooks-test: all passed\n");
	return 0;
}
