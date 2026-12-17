// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The controller press sounds on the desktop (gui/src/presssounds.cpp) without an output: the real recordings
// (web/sounds/presses, in this test's resources as the app has them) decoded, a friend's press heard from their
// side, our own never, the setting off and the level, mashing quieter than single presses, and the live stream's tap
// getting what plays. The rules themselves are test/web/press-vectors.json's. Run: build/gui/presssounds-test

#include "presssounds.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

namespace {

constexpr size_t kBlock = 480; // as the output asks: 10 ms

struct Heard
{
	double left = 0.0;  // peak, 0..1
	double right = 0.0;
	double energy = 0.0;
};

/** What plays over `seconds`, in the output's blocks. */
Heard Listen(PressSounds &p, double seconds, std::vector<int16_t> *all = nullptr)
{
	Heard h;
	std::vector<int16_t> block(kBlock * 2);
	for(size_t done = 0; done < static_cast<size_t>(seconds * PressSounds::kRate); done += kBlock)
	{
		p.Render(block.data(), kBlock);
		for(size_t i = 0; i < kBlock; i++)
		{
			const double l = block[i * 2] / 32768.0;
			const double r = block[i * 2 + 1] / 32768.0;
			h.left = std::max(h.left, std::abs(l));
			h.right = std::max(h.right, std::abs(r));
			h.energy += l * l + r * r;
		}
		if(all)
			all->insert(all->end(), block.begin(), block.end());
	}
	return h;
}

press::Seen Player(int slot, uint32_t buttons, double place, press::Set set = press::PlayStation, int r2 = 0)
{
	press::Seen s;
	s.slot = slot;
	s.pad.buttons = buttons;
	s.pad.r2 = r2;
	s.place = place;
	s.set = set;
	return s;
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	double now = 100.0;
	const auto clock = [&now]() { return now; };
	const int kOwn = 1;

	std::printf("== Loading the recordings and a friend's press on the right\n");
	{
		PressSounds p(nullptr);
		p.SetHeadless(clock);
		// The first look: what is held makes no sound
		p.Look({ Player(1, 0, 0.0), Player(2, 0, 0.6) }, kOwn, true, 100, QString());
		CHECK(Listen(p, 0.05).energy == 0.0);
		now += 0.033;
		p.Look({ Player(1, 0, 0.0), Player(2, 1, 0.6) }, kOwn, true, 100, QString());
		const Heard press = Listen(p, 0.2);
		std::printf("    Cross: peak left %.3f right %.3f\n", press.left, press.right);
		CHECK(press.energy > 0.0);
		CHECK(press.right > press.left * 1.5);
		CHECK(press.right < 0.95); // no clipping at full level
		// Its release, softer
		now += 0.1;
		p.Look({ Player(1, 0, 0.0), Player(2, 0, 0.6) }, kOwn, true, 100, QString());
		const Heard release = Listen(p, 0.2);
		std::printf("    its release: peak right %.3f\n", release.right);
		CHECK(release.energy > 0.0);
		CHECK(release.right < press.right);
		// Gone after it: quiet
		CHECK(Listen(p, 0.1).energy == 0.0);
	}

	std::printf("== Our own presses: silent\n");
	{
		PressSounds p(nullptr);
		p.SetHeadless(clock);
		for(int i = 0; i < 12; i++)
		{
			now += 0.05;
			p.Look({ Player(kOwn, i % 2 ? 0x0f0fu : 0u, 0.0, press::PlayStation, i % 2 ? 255 : 0), Player(2, 0, 0.6) }, kOwn, true, 100, QString());
		}
		CHECK(Listen(p, 0.3).energy == 0.0);
	}

	std::printf("== Off: nothing, and on again starts afresh\n");
	{
		PressSounds p(nullptr);
		p.SetHeadless(clock);
		int tapped = 0;
		p.SetTap([&tapped](const int16_t *, size_t) { tapped++; });
		p.Look({ Player(2, 0, -0.5) }, kOwn, false, 100, QString());
		now += 0.033;
		p.Look({ Player(2, 1, -0.5) }, kOwn, false, 100, QString());
		CHECK(Listen(p, 0.2).energy == 0.0);
		// On with Cross still held: no sound for it
		now += 0.033;
		p.Look({ Player(2, 1, -0.5) }, kOwn, true, 100, QString());
		CHECK(Listen(p, 0.2).energy == 0.0);
		CHECK(tapped > 0); // the tap gets every block, quiet ones too
	}

	std::printf("== The level: 0 is silent, 50 about 12 dB under 100; from the left\n");
	{
		double peak[3] = {};
		const int volumes[3] = { 0, 50, 100 };
		for(int v = 0; v < 3; v++)
		{
			PressSounds p(nullptr);
			p.SetHeadless(clock);
			p.Look({ Player(0, 0, -0.6, press::Xbox) }, kOwn, true, volumes[v], QString());
			now += 0.033;
			p.Look({ Player(0, 4, -0.6, press::Xbox) }, kOwn, true, volumes[v], QString());
			const Heard h = Listen(p, 0.2);
			peak[v] = std::max(h.left, h.right);
			if(v)
				CHECK(h.left > h.right * 1.5);
		}
		std::printf("    peaks: %.4f %.4f %.4f\n", peak[0], peak[1], peak[2]);
		CHECK(peak[0] == 0.0);
		// The setting's curve is (v/100)^2; the recording and its pitch differ a little per press
		CHECK(peak[1] > 0.0 && peak[2] > peak[1] * 2.0 && peak[2] < peak[1] * 8.0);
	}

	std::printf("== Mashing: quieter than single presses, never piling up\n");
	{
		PressSounds single(nullptr);
		single.SetHeadless(clock);
		double calm = 0.0;
		for(int i = 0; i < 6; i++)
		{
			now += 0.6;
			single.Look({ Player(0, 0, 0.0, press::Xbox) }, kOwn, true, 100, QString());
			Listen(single, 0.1);
			now += 0.033;
			single.Look({ Player(0, 4, 0.0, press::Xbox) }, kOwn, true, 100, QString());
			const Heard h = Listen(single, 0.1);
			calm += h.energy;
		}
		calm /= 6;
		PressSounds mash(nullptr);
		mash.SetHeadless(clock);
		std::vector<int16_t> all;
		double fast = 0.0;
		int presses = 0;
		mash.Look({ Player(0, 0, 0.0, press::Xbox) }, kOwn, true, 100, QString());
		// 15 a second for two seconds: a look every 33 ms, pressed every other one
		for(int i = 1; i <= 60; i++)
		{
			now += 0.033;
			const bool down = i % 2 == 1;
			mash.Look({ Player(0, down ? (i % 4 == 1 ? 4u : 1u) : 0u, 0.0, press::Xbox) }, kOwn, true, 100, QString());
			const Heard h = Listen(mash, 0.033, &all);
			if(i > 30 && down)
			{
				fast += h.energy;
				presses++;
			}
		}
		fast /= std::max(1, presses);
		std::printf("    energy of a press: calm %.4f, in the second second of mashing %.4f\n", calm, fast);
		CHECK(fast < calm * 0.75);
		int16_t loudest = 0;
		for(int16_t v : all)
			loudest = std::max<int16_t>(loudest, static_cast<int16_t>(std::abs(v)));
		CHECK(loudest < 32000);
	}

	std::printf("== The tap gets what plays\n");
	{
		PressSounds p(nullptr);
		p.SetHeadless(clock);
		std::vector<int16_t> tapped;
		p.SetTap([&tapped](const int16_t *pcm, size_t frames) { tapped.insert(tapped.end(), pcm, pcm + frames * 2); });
		p.Look({ Player(3, 0, 0.2) }, kOwn, true, 60, QString());
		now += 0.033;
		p.Look({ Player(3, 0x4000u, 0.2) }, kOwn, true, 60, QString()); // the touchpad
		std::vector<int16_t> heard;
		Listen(p, 0.2, &heard);
		CHECK(tapped == heard);
		CHECK(std::any_of(heard.begin(), heard.end(), [](int16_t v) { return v != 0; }));
	}

	std::printf("== Looks far apart: what is held then makes no sound\n");
	{
		PressSounds p(nullptr);
		p.SetHeadless(clock);
		p.Look({ Player(2, 0, 0.0) }, kOwn, true, 100, QString());
		// The controllers were not shown for a second; meanwhile Cross went down
		now += 1.0;
		p.Look({ Player(2, 1, 0.0) }, kOwn, true, 100, QString());
		CHECK(Listen(p, 0.2).energy == 0.0);
	}

	std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
