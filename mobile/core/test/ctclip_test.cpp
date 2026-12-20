// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips in the phone core (ctclip.h): what a session hands over through its taps becomes a kept clip, with who
// was there, who talked and nobody who asked to be left out; off it keeps nothing, switched on it knows what
// still holds; a guest and a host tell each other; and the MP4 of a part of it, with its sound.

#include "ctclip.h"
#include "ctclip_internal.h"
#include "ctemotes.h"
#include "ctlive.h"
#include "ctlive_internal.h"

#include <coplay/client.h>
#include <coplay/host.h>
#include <coplay/socket.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace coplay;

static int failures = 0;
static int checks = 0;

static void Check(bool ok, const char *what)
{
	checks++;
	if(!ok)
	{
		fprintf(stderr, "FAILED: %s\n", what);
		failures++;
	}
}

static std::vector<uint8_t> ReadAll(const std::string &path)
{
	std::vector<uint8_t> out;
	if(FILE *f = fopen(path.c_str(), "rb"))
	{
		uint8_t buf[65536];
		for(size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;)
			out.insert(out.end(), buf, buf + n);
		fclose(f);
	}
	return out;
}

static bool Contains(const std::vector<uint8_t> &data, const char *word)
{
	const std::string w = word;
	return std::search(data.begin(), data.end(), w.begin(), w.end()) != data.end();
}

static void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static const std::vector<uint8_t> kConfig = {0, 0, 0, 1, 0x67, 0x42, 0xc0, 0x1f, 0x11, 0, 0, 0, 1, 0x68, 0xce, 0x3c, 0x80};

static std::vector<uint8_t> Picture(bool key, int i)
{
	std::vector<uint8_t> p = {0, 0, 0, 1, static_cast<uint8_t>(key ? 0x65 : 0x41), 0x9a};
	p.resize(200, static_cast<uint8_t>(i | 1));
	return p;
}

/** Plays for `ms` through the taps the sessions use: 50 pictures a second, the game's sound, player 2 and oneself talking. */
static void Play(int ms, void *source)
{
	std::vector<int16_t> game(960 * 2), voice(960), quiet(960, 3);
	for(size_t i = 0; i < voice.size(); i++)
	{
		game[i * 2] = game[i * 2 + 1] = static_cast<int16_t>(2000 * std::sin(i * 0.03));
		voice[i] = static_cast<int16_t>(6000 * std::sin(i * 0.08));
	}
	const auto begin = std::chrono::steady_clock::now();
	for(int i = 0; i < ms / 20; i++)
	{
		const std::vector<uint8_t> p = Picture(i % 25 == 0, i);
		ctlive::VideoFrame(source, nullptr, p.data(), p.size(), i % 25 == 0);
		ctlive::Sound(CT_LIVE_GAME, 0, game.data(), 960, 2, 48000);
		ctlive::Sound(CT_LIVE_VOICE, 2, i * 20 < ms / 2 ? voice.data() : quiet.data(), 960, 1, 48000);
		ctlive::Sound(CT_LIVE_VOICE, 3, voice.data(), 960, 1, 48000);
		ctlive::Sound(CT_LIVE_MIC, 0, voice.data(), 960, 1, 48000);
		ctlive::Sound(CT_LIVE_ROOM_MUSIC, 0, game.data(), 960, 2, 48000);
		std::this_thread::sleep_until(begin + std::chrono::milliseconds((i + 1) * 20));
	}
}

static void TestKeep(const std::string &dir)
{
	const std::string path = dir + "/one.ctclip";
	int source = 0;
	ct_clip_set_on(0);
	Check(ct_clip_save(path.c_str(), "Game", 1) == 0, "off there is nothing to keep");
	// What came before clips were switched on still holds: the parameter sets, who is there
	ctlive::VideoConfig(&source, nullptr, CT_CODEC_H264, 1280, 720, kConfig.data(), kConfig.size());
	const BlobData face = std::make_shared<std::vector<uint8_t>>(std::vector<uint8_t>{1, 2, 3});
	std::vector<ctclip::Who> who(3);
	who[0].person = {1, "Leo", true, false};
	who[1].person = {2, "Nova", false, false};
	who[1].camera = true;
	who[1].avatar.size = 3;
	who[2].person = {3, "Mia", false, true}; // asked to be left out
	// Nova holds an Xbox controller in colours of her own and wears a nameplate; Leo's skin is not the project's
	who[1].controller = ControllerKind::Xbox;
	who[1].look.kind = LookKind::Colour;
	who[1].look.colour = "PS5 (black)";
	who[1].look.colour_xb = "Xbox (blue)";
	who[1].wears = {"plate:galaxy", "entrance:comet"};
	who[0].controller = ControllerKind::DualSense;
	who[0].look.kind = LookKind::Skin;
	who[0].look.skin.size = 3;
	const auto faces = [&](const BlobRef &) { return face; };
	ctclip::People(who, faces);
	ct_clip_set_on(1);
	Check(ct_clip_on() == 1, "on");
	// The length as Settings has it, also while it is on: nothing is forgotten (how much is kept: coplay-tests)
	ct_clip_set_seconds(60);
	ct_clip_set_seconds(120);
	Check(ct_clip_on() == 1, "still on with another length");
	Check(ct_clip_save(path.c_str(), "Game", 1) == 0, "nothing played yet: nothing to keep");
	const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
	ctclip::Cam(2, jpeg, sizeof(jpeg));
	Play(1200, &source);
	InputsSnapshot inputs;
	inputs.players.resize(2);
	inputs.players[0].slot = 1;
	inputs.players[1].slot = 2;
	inputs.players[1].buttons = 1u << 1;
	inputs.players[1].left_x = -32768;
	ctclip::Pads(inputs);
	ctclip::Pads(inputs);
	Emote thrown;
	thrown.slot = 2;
	thrown.id = 5;
	thrown.pack = "free";
	thrown.index = 4;
	ctclip::Emote(thrown);
	Play(300, &source);
	who[1].camera = false;
	// Somebody new comes in
	who.resize(4);
	who[3].person = {4, "Ben", false, false};
	ctclip::People(who, faces);
	Play(300, &source);
	const int seconds = ct_clip_save(path.c_str(), "Ratchet & Clank", 1234567890123);
	Check(seconds == 2, "two seconds were kept");

	const std::vector<uint8_t> data = ReadAll(path);
	Clip clip;
	std::string error;
	Check(Clip::Read(data.data(), data.size(), clip, &error), "the file is a clip");
	Check(clip.game == "Ratchet & Clank" && clip.made_ms == 1234567890123, "its game and when it was made");
	const std::vector<ClipPerson> people = clip.People();
	Check(people.size() == 4 && people[0].name == "Leo" && people[0].self, "oneself first");
	std::string looks, emotes, entrances;
	std::vector<const ClipPiece *> pads;
	int skins = 0;
	for(const ClipPiece &p : clip.pieces)
	{
		const std::string text(p.data->begin(), p.data->end());
		if(p.kind == ClipPieceKind::Style && p.track == 2)
			looks = text;
		emotes += p.kind == ClipPieceKind::Emote ? text : "";
		entrances += p.kind == ClipPieceKind::Entrance ? std::to_string(p.track) + text : "";
		skins += p.kind == ClipPieceKind::Skin;
		if(p.kind == ClipPieceKind::Pad)
			pads.push_back(&p);
	}
	Check(looks == R"j({"shape":"xb","colour":"PS5 (black)","own":"Xbox (blue)","plate":"galaxy"})j", "how Nova's controller and name look");
	Check(skins == 0, "a skin that is not the project's is in no clip");
	Check(pads.size() == 1 && pads[0]->track == 2 && (*pads[0]->data)[3] == 2 && (*pads[0]->data)[6] == 0x81, "what is held is told once");
	Check(emotes == R"({"pack":"free","index":4,"id":5})", "the emote that was thrown");
	Check(entrances.find(R"(4{"entrance":"hello","name":"Ben")") == 0, "who came in, in Pop in");
	Check(std::any_of(people.begin(), people.end(), [](const ClipPerson &p) { return p.name == "Mia" && p.left_out; }), "who asked to be left out is marked");
	Check(clip.Cams() == std::vector<uint8_t>{2}, "the webcam that was on");
	int configs = 0, pictures = 0, own = 0, friends = 0, music = 0, cam_off = 0, face_pieces = 0;
	uint32_t talked = 0;
	for(const ClipPiece &p : clip.pieces)
	{
		configs += p.kind == ClipPieceKind::Config && *p.data == kConfig;
		pictures += p.kind == ClipPieceKind::Video;
		own += p.kind == ClipPieceKind::Audio && p.track == kClipVoice + 1;
		friends += p.kind == ClipPieceKind::Audio && p.track == kClipVoice + 2;
		music += p.kind == ClipPieceKind::Audio && p.track != kClipGame && p.track < kClipVoice;
		cam_off += p.kind == ClipPieceKind::Cam && p.data->empty();
		face_pieces += p.kind == ClipPieceKind::Face && *p.data == *face;
		if(p.kind == ClipPieceKind::Talk && p.data->size() == 4)
			talked |= static_cast<uint32_t>((*p.data)[0]) << 24 | (*p.data)[1] << 16 | (*p.data)[2] << 8 | (*p.data)[3];
	}
	Check(configs == 1 && pictures >= 80, "the picture with its parameter sets from before");
	Check(own > 50 && friends > 50, "one's own voice at one's own place, and the friend's");
	Check(music == 0, "the room's music is in no clip");
	Check(cam_off == 1, "the webcam went off");
	Check(face_pieces == 1, "the friend's own picture");
	Check((talked & (1u << 2)) && (talked & (1u << 1)), "who talked");

	// Mia asked to be left out: her voice is not in the mix, the others' are
	const std::vector<int16_t> all = MixClip(clip, clip.start_ms, clip.end_ms, ClipSound{});
	Check(!all.empty() && *std::max_element(all.begin(), all.end()) < 15000, "nobody left out is heard");

	ct_clip_set_on(0);
	Check(ct_clip_save(path.c_str(), "", 1) == 0, "switched off it forgets");
	ct_clip_set_on(1);
	Play(1100, &source);
	Check(ct_clip_save("/no/such/folder/x.ctclip", "", 1) == -1, "a file that cannot be written is said");
	ct_clip_set_on(0);
	ctlive::SourceGone(&source);
	ctlive::SourceFreed(&source);
	ctclip::PeopleGone();
}

static void TestVideo(const std::string &dir)
{
	const std::string path = dir + "/one.ctclip", out = dir + "/one.mp4";
	Check(ct_clip_video_new((dir + "/none.ctclip").c_str(), 0, 1000, 1920, 1080) == nullptr, "no file, no video");
	int source = 0;
	ct_clip_alone_look(4, "PS5", "PS4 (red)", "", "sakura", nullptr, 0);
	ct_clip_alone("Leo", nullptr, 0);
	ct_clip_set_on(1);
	PadState own;
	own.buttons = 4;
	ctclip::OwnPad(own);
	ctlive::VideoConfig(&source, nullptr, CT_CODEC_H264, 1280, 720, kConfig.data(), kConfig.size());
	Play(1600, &source);
	Check(ct_clip_save(path.c_str(), "", 5) == 2, "a clip of one who plays alone");
	const std::vector<uint8_t> kept = ReadAll(path);
	Check(Contains(kept, R"j({"shape":"ds4","colour":"PS5","own":"PS4 (red)","plate":"sakura"})j"), "with the own look");
	ct_clip_set_on(0);
	ct_clip_alone(nullptr, nullptr, 0);
	ctlive::SourceGone(&source);
	ctlive::SourceFreed(&source);

	ct_clip_video *v = ct_clip_video_new(path.c_str(), 0, 1000, 1080, 1920);
	Check(v != nullptr, "a video of its first second");
	const size_t frames = ct_clip_video_sound(v, 0, nullptr, 0);
	Check(frames > 47000 && frames <= 48000, "a second of sound");
	std::vector<int16_t> pcm(1024 * 2);
	size_t got = 0, loud = 0;
	for(size_t n; (n = ct_clip_video_sound(v, got, pcm.data(), 1024)) > 0; got += n)
		loud += std::any_of(pcm.begin(), pcm.begin() + static_cast<long>(n * 2), [](int16_t s) { return s > 1000; });
	Check(got == frames && loud > 30, "all of it, and not silent");
	// Without the game, with an emote's sound at half a second
	const std::vector<int16_t> blip(480 * 2, 8000);
	ct_clip_video_levels(v, 0, 100, 1u << 0 | 1u << 2 | 1u << 3); // and nobody who talks in it
	ct_clip_video_extra(v, 500, 50, blip.data(), 480);
	int before = 0, at = 0;
	for(size_t from : {size_t(0), size_t(24000)})
	{
		ct_clip_video_sound(v, from, pcm.data(), 480);
		(from ? at : before) = *std::max_element(pcm.begin(), pcm.begin() + 960);
	}
	Check(before == 0 && at >= 3998 && at <= 4002, "the volumes and a sound of one's own");
	const uint8_t nothing[] = {0, 0, 0, 1, 0x09, 0x10};
	Check(ct_clip_video_picture(v, nothing, sizeof(nothing), 0, 0) == 0, "what holds no picture is none");
	std::vector<uint8_t> first = kConfig;
	const std::vector<uint8_t> key = Picture(true, 0);
	first.insert(first.end(), key.begin(), key.end());
	Check(ct_clip_video_picture(v, first.data(), first.size(), 0, 1) == 1, "its first picture, parameter sets in front");
	for(int i = 1; i < 30; i++)
	{
		const std::vector<uint8_t> p = Picture(false, i);
		ct_clip_video_picture(v, p.data(), p.size(), i * 1000000LL / 30, 0);
	}
	const uint8_t asc[] = {0x11, 0x90};
	ct_clip_video_aac_config(v, asc, sizeof(asc), 2048);
	const std::vector<uint8_t> aac(120, 0x21);
	for(int i = 0; i < 49; i++)
		ct_clip_video_aac(v, aac.data(), aac.size());
	Check(ct_clip_video_finish(v, out.c_str(), 1000000) == 1, "written");
	const std::vector<uint8_t> mp4 = ReadAll(out);
	Check(Contains(mp4, "ftyp") && Contains(mp4, "avcC") && Contains(mp4, "mp4a") && Contains(mp4, "moov"), "an MP4 with both tracks");
	Check(ct_clip_video_finish(v, "/no/such/folder/x.mp4", 1000000) == 0, "one that cannot be written is said");
	ct_clip_video_free(v);
	ct_clip_video_free(nullptr);
}

/** Create held and the right stick pressed: a clip, no emote, no wheel, nothing for the game. */
static void TestCombo()
{
	constexpr uint32_t kShare = 1u << 13, kR3 = 1u << 11;
	ctemotes::Combo combo;
	int sent = 0;
	const std::vector<std::string> packs = {"free"};
	const auto send = [&](const std::string &, int) { sent++; return true; };
	uint32_t b = kShare;
	combo.Apply(b, 0, true, packs, "free", send, nullptr);
	b = kShare | kR3;
	combo.Apply(b, 50, true, packs, "free", send, nullptr);
	Check(combo.keep && b == 0 && sent == 0, "the right stick asks for a clip and stays here");
	combo.keep = false;
	b = kShare | kR3;
	combo.Apply(b, 60, true, packs, "free", send, nullptr);
	Check(!combo.keep, "held it asks once");
	Check(combo.WheelJson(100, 1).find("\"shown\":false") != std::string::npos, "no wheel for it");
	b = 0;
	combo.Apply(b, 120, true, packs, "free", send, nullptr);
	Check(b == 0, "and Create is no press for the game");
	b = kR3;
	combo.Apply(b, 200, true, packs, "free", send, nullptr);
	Check(b == kR3 && !combo.keep, "without Create it is the game's");
}

/** A guest of this core saves one: the host hears it; the host saves one: the guest's display hears it. */
static void TestTell()
{
	std::atomic<int> host_heard{0}, host_slot{-1};
	std::atomic<int> guest_heard{0};
	HostConfig config;
	config.port = 0;
	config.secret = GenerateSecret();
	config.name = "Nova";
	HostCallbacks hcb;
	hcb.on_clip = [&](const ClipNews &n) { host_heard = n.seconds; host_slot = n.slot; };
	Host host(config, hcb);
	std::string error;
	Check(host.Start(&error), "a host in this process");
	ct_callbacks cb{};
	cb.user = &guest_heard;
	cb.emote = [](void *user, const char *json) {
		if(std::string(json) == "{\"clip\":{\"slot\":0,\"seconds\":12}}")
			(*static_cast<std::atomic<int> *>(user))++;
	};
	char why[256] = "";
	Invite link;
	link.host = "127.0.0.1";
	link.port = host.Port();
	link.secret = config.secret;
	const std::string invite = EncodeInvite(link);
	ct_session *s = ct_session_new(invite.c_str(), "Leo", 42, 1, &cb, why, sizeof(why));
	Check(s != nullptr, why);
	ct_session_set_network(s, 0, "");
	Check(s && ct_session_connect(s, why, sizeof(why)) == 1, why);
	ct_session_start(s);
	for(int i = 0; i < 100 && host.Guests().empty(); i++)
		Sleep(20);
	ct_session_tell_clip(s, 30);
	for(int i = 0; i < 150 && !host_heard; i++)
		Sleep(20);
	host.TellClip(12);
	for(int i = 0; i < 150 && !guest_heard; i++)
		Sleep(20);
	Sleep(300);
	Check(host_heard == 30 && host_slot > 0, "the host hears who saved how much");
	Check(guest_heard == 1, "the guest's display hears the host's, once");
	ct_session_tell_clip(nullptr, 3);
	ct_host_tell_clip(nullptr, 3);
	ct_session_free(s);
	host.Stop();
}

int main(int argc, char **argv)
{
	const std::string dir = argc > 1 ? argv[1] : ".";
	TestKeep(dir);
	TestVideo(dir);
	TestCombo();
	TestTell();
	remove((dir + "/one.ctclip").c_str());
	remove((dir + "/one.mp4").c_str());
	printf("%d checks, %d failed\n", checks, failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
