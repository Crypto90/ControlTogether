// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "presssounds.h"
#include "audiodevices.h"
#include "sounddecoder.h"

#include <chiaki/log.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
/** A sound giving way fades out in 4 ms. */
constexpr float kFadeStep = 1.0f / (PressSounds::kRate * 0.004f);
/** The level follows the setting within 50 ms: no click when it moves. */
constexpr float kLevelStep = 1.0f / (PressSounds::kRate * 0.05f);
/** Looks further apart than this: the controllers were not shown in between, start afresh. */
constexpr double kStale = 0.25;
constexpr double kQuarterPi = 0.78539816339744830962;

const char *const kKinds[press::KindCount] = { "face", "dpad", "shoulder", "trigger", "stick", "touchpad", "system" };
const char *const kSets[press::SetCount] = { "ps", "xb" };

double Now()
{
	using namespace std::chrono;
	return duration<double>(steady_clock::now().time_since_epoch()).count();
}
}

PressSounds::PressSounds(ChiakiLog *log)
	: log(log), rules(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()))
{
	gate = std::make_shared<Gate>();
	gate->owner = this;
}

PressSounds::~PressSounds()
{
	Close();
	std::lock_guard<std::mutex> lock(gate->mutex);
	gate->owner = nullptr;
}

void PressSounds::SetHeadless(std::function<double()> c)
{
	Close();
	headless = true;
	clock = std::move(c);
}

bool PressSounds::Load()
{
	QFile json(QStringLiteral(":/sounds/presses/presses.json"));
	QFile mp3(QStringLiteral(":/sounds/presses/presses.mp3"));
	if(!json.open(QIODevice::ReadOnly) || !mp3.open(QIODevice::ReadOnly))
	{
		CHIAKI_LOGE(log, "Press sounds: the recordings are missing from the resources");
		load_failed = true;
		return false;
	}
	const QJsonObject bank_json = QJsonDocument::fromJson(json.readAll()).object();
	sound::Pcm pcm;
	QString error;
	if(!sound::DecodeAll(mp3.readAll(), &pcm, &error) || pcm.size() < 2)
	{
		CHIAKI_LOGE(log, "Press sounds: the recordings cannot be read: %s", qPrintable(error));
		load_failed = true;
		return false;
	}
	bank.resize(pcm.size() / 2);
	for(size_t i = 0; i < bank.size(); i++)
		bank[i] = pcm[i * 2] / 32768.0f;
	for(const QJsonValue &c : bank_json.value(QStringLiteral("clips")).toArray())
	{
		const QJsonArray a = c.toArray();
		const size_t from = static_cast<size_t>(std::max(0.0, a.at(0).toDouble()) * kRate);
		const size_t length = static_cast<size_t>(std::max(0.0, a.at(1).toDouble()) * kRate);
		// Never past the end of what was decoded
		const size_t safe = from < bank.size() ? std::min(length, bank.size() - from) : 0;
		clips.push_back({ from, safe });
	}
	press::Counts counts{};
	const QJsonObject sets = bank_json.value(QStringLiteral("sets")).toObject();
	for(int s = 0; s < press::SetCount; s++)
	{
		const QJsonObject kinds = sets.value(QLatin1String(kSets[s])).toObject();
		for(int k = 0; k < press::KindCount; k++)
		{
			const QJsonObject edges = kinds.value(QLatin1String(kKinds[k])).toObject();
			for(int e = 0; e < 2; e++)
			{
				for(const QJsonValue &id : edges.value(e == press::Down ? QStringLiteral("down") : QStringLiteral("up")).toArray())
				{
					const int i = id.toInt(-1);
					if(i >= 0 && i < static_cast<int>(clips.size()) && clips[i].second > 1)
						lists[s][k][e].push_back(i);
				}
				counts[s][k][e] = static_cast<int>(lists[s][k][e].size());
			}
		}
	}
	rules.SetCounts(counts);
	loaded = true;
	return true;
}

void PressSounds::Look(const std::vector<press::Seen> &seen, int own_slot, bool on, int volume, const QString &device)
{
	if(!on)
	{
		if(!device_name.isNull())
			Close();
		rules.Forget();
		last_look = -1.0;
		return;
	}
	if(!loaded && (load_failed || !Load()))
		return;
	if(!headless && (device_name.isNull() || device != device_name))
		Open(device);
	level = static_cast<float>(press::LevelGain(volume));

	const double now = clock ? clock() : Now();
	if(last_look < 0.0 || now - last_look > kStale)
		rules.Forget();
	last_look = now;
	const std::vector<press::Sound> sounds = rules.Look(now, seen, own_slot);
	// Not before the output plays: what waited would come all at once
	if(sounds.empty() || (!open && !headless))
		return;

	std::lock_guard<std::mutex> lock(mix_mutex);
	for(const press::Sound &s : sounds)
	{
		const std::vector<int> &list = lists[s.set][s.kind][s.edge];
		if(s.pick < 0 || s.pick >= static_cast<int>(list.size()))
			continue;
		const auto &clip = clips[list[s.pick]];
		int id = 0;
		for(int gone : admitted.Admit(s.slot, now + s.delay, clip.second / static_cast<double>(kRate) / s.pitch, &id))
		{
			for(Voice &v : voices)
			{
				if(v.id != gone)
					continue;
				if(v.start_frame >= frames_out)
					v.pos = static_cast<double>(v.length); // not begun yet: it simply does not
				else
					v.fading = true;
			}
		}
		// Equal power: as loud in the middle as at either side
		const double angle = (s.pan + 1.0) * kQuarterPi;
		Voice v;
		v.id = id;
		v.start_frame = frames_out + static_cast<int64_t>(s.delay * kRate);
		v.from = clip.first;
		v.length = clip.second;
		v.pos = 0.0;
		v.step = s.pitch;
		v.left = static_cast<float>(s.gain * std::cos(angle));
		v.right = static_cast<float>(s.gain * std::sin(angle));
		v.fading = false;
		v.fade = 1.0f;
		voices.push_back(v);
	}
}

void PressSounds::Open(const QString &name)
{
	Close();
	device_name = name.isNull() ? QStringLiteral("") : name;
	uint64_t gen;
	{
		std::lock_guard<std::mutex> lock(gate->mutex);
		gen = ++gate->gen;
	}
	Link *l = new Link{ gate, gen };
	AudioDevices::Post([l, name = name.toUtf8()]() {
		SDL_AudioSpec want;
		SDL_zero(want);
		want.freq = kRate;
		want.format = AUDIO_S16SYS;
		want.channels = 2;
		// 10 ms: the click comes with the picture of the press
		want.samples = 480;
		want.callback = Callback;
		want.userdata = l;
		SDL_AudioSpec have;
		AudioDevices::TestDelay();
		SDL_AudioDeviceID dev = SDL_OpenAudioDevice(name.isEmpty() ? nullptr : name.constData(), 0, &want, &have, 0);
		if(!dev && !name.isEmpty())
			dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
		const QString error = dev ? QString() : QString::fromUtf8(SDL_GetError());
		bool handed = false;
		{
			std::lock_guard<std::mutex> lock(l->gate->mutex);
			PressSounds *self = l->gate->owner;
			if(self && l->gate->gen == l->gen)
			{
				if(dev)
				{
					self->device = dev;
					self->link = l;
					self->open = true;
					handed = true;
					CHIAKI_LOGI(self->log, "Press sounds: output open");
				}
				else
					CHIAKI_LOGE(self->log, "Press sounds: cannot open the output: %s", qPrintable(error));
			}
		}
		if(handed)
			SDL_PauseAudioDevice(dev, 0);
		else
		{
			if(dev)
				SDL_CloseAudioDevice(dev);
			delete l;
		}
	});
}

void PressSounds::Close()
{
	open = false;
	device_name = QString();
	SDL_AudioDeviceID dev;
	Link *l;
	{
		std::lock_guard<std::mutex> lock(gate->mutex);
		gate->gen++;
		dev = device;
		l = link;
		device = 0;
		link = nullptr;
	}
	if(dev)
		AudioDevices::Post([dev, l]() {
			SDL_CloseAudioDevice(dev);
			delete l;
		});
	std::lock_guard<std::mutex> lock(mix_mutex);
	voices.clear();
	admitted.Clear();
}

void PressSounds::Callback(void *user, Uint8 *stream, int len)
{
	Link *l = static_cast<Link *>(user);
	std::lock_guard<std::mutex> lock(l->gate->mutex);
	PressSounds *self = l->gate->owner;
	if(self && l->gate->gen == l->gen)
		self->Fill(reinterpret_cast<int16_t *>(stream), static_cast<size_t>(len) / (sizeof(int16_t) * 2));
	else
		memset(stream, 0, static_cast<size_t>(len));
}

void PressSounds::Fill(int16_t *out, size_t frames)
{
	mix.assign(frames * 2, 0.0f);
	// The level glides only while something plays: after quiet, a new sound starts at the setting's level
	const float target = level;
	if(quiet)
		gain = target;
	{
		std::lock_guard<std::mutex> lock(mix_mutex);
		for(Voice &v : voices)
		{
			for(size_t i = 0; i < frames; i++)
			{
				if(frames_out + static_cast<int64_t>(i) < v.start_frame)
					continue;
				const size_t at = static_cast<size_t>(v.pos);
				if(at + 1 >= v.length)
				{
					v.pos = static_cast<double>(v.length);
					break;
				}
				float g = 1.0f;
				if(v.fading)
				{
					g = v.fade;
					v.fade -= kFadeStep;
					if(v.fade <= 0.0f)
					{
						v.pos = static_cast<double>(v.length);
						break;
					}
				}
				const float frac = static_cast<float>(v.pos - at);
				const float s = (bank[v.from + at] * (1.0f - frac) + bank[v.from + at + 1] * frac) * g;
				mix[i * 2] += s * v.left;
				mix[i * 2 + 1] += s * v.right;
				v.pos += v.step;
			}
		}
		voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice &v) { return v.pos + 1.0 >= v.length; }),
			voices.end());
		frames_out += static_cast<int64_t>(frames);
		quiet = voices.empty();
	}
	for(size_t i = 0; i < frames; i++)
	{
		if(gain > target)
			gain = std::max(target, gain - kLevelStep);
		else if(gain < target)
			gain = std::min(target, gain + kLevelStep);
		for(int c = 0; c < 2; c++)
			out[i * 2 + c] = static_cast<int16_t>(std::clamp(mix[i * 2 + c] * gain, -1.0f, 1.0f) * 32767.0f);
	}
	// The live stream hears what we hear
	if(tap)
		tap(out, frames);
}
