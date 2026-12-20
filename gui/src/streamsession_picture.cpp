// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Pictures: the console's own (the original) and a smaller one this computer encodes for guests
// whose connection cannot carry the original (coplay/include/coplay/protocol.h, PictureStep).
// The host makes the smaller one only while a guest gets it (smallerpicture.h); a guest chooses
// Auto, the original or the smaller one, and its decoder follows the codec it is sent.

#include "streamsession.h"
#include "smallerpicture.h"

#include <coplay/client.h>
#include <coplay/host.h>

#include <chiaki/ffmpegdecoder.h>

// ------------------------------------------------------------------ host

void StreamSession::CoPlayPictureHost(coplay::HostConfig &config, coplay::HostCallbacks &callbacks,
	const StreamSessionConnectInfo &connect_info)
{
	config.offer_smaller = connect_info.coplay_offer_smaller;
	// On the sharing thread; the encoder starts and stops on ours
	callbacks.on_smaller_wanted = [this](bool wanted) {
		QMetaObject::invokeMethod(this, [this, wanted] { CoPlaySmallerWanted(wanted); }, Qt::QueuedConnection);
	};
	callbacks.on_smaller_keyframe_needed = [] { SmallerPicture::Get().RequestKeyframe(); };
}

void StreamSession::CoPlaySmallerWanted(bool wanted)
{
	coplay::Host *host = CoPlayHost();
	SmallerPicture &picture = SmallerPicture::Get();
	if(!wanted || !host || !IsCoPlayHosting())
	{
		if(picture.Running())
			CHIAKI_LOGI(GetChiakiLog(), "Play Together: nobody gets the smaller picture, no longer encoding it");
		picture.Stop();
		emit CoPlayChanged();
		return;
	}
	// It is made from the picture this computer decodes and shows
	if(IsPcSource())
	{
		host->SmallerUnavailable("a game on this computer is shared as it is captured");
		return;
	}
	if(local_video_off)
	{
		host->SmallerUnavailable("this computer does not show the picture (controller only)");
		return;
	}
	const coplay::PictureFormat format = host->SmallerFormat();
	SmallerPicture::Callbacks cb;
	// The host outlives the encoder: CoPlayPictureStop() comes before the host stops
	cb.on_video = [host](const uint8_t *data, size_t size) { host->PushSmallerVideo(data, size); };
	cb.on_error = [host](const std::string &why) { host->SmallerUnavailable(why); };
	ChiakiLog *session_log = GetChiakiLog();
	cb.on_log = [session_log](const std::string &line) { CHIAKI_LOGI(session_log, "Play Together: %s", line.c_str()); };
	std::string error;
	if(!picture.Start(format.width, format.height, format.fps, static_cast<int>(format.kbps), cb, &error))
	{
		CHIAKI_LOGW(GetChiakiLog(), "Play Together: the smaller picture cannot be made: %s", error.c_str());
		host->SmallerUnavailable(error);
		return;
	}
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: encoding the smaller picture, %ux%u at %u fps, %u kbit/s, with %s",
		static_cast<unsigned>(format.width), static_cast<unsigned>(format.height), static_cast<unsigned>(format.fps),
		static_cast<unsigned>(format.kbps), picture.Encoder().c_str());
	emit CoPlayChanged();
}

void StreamSession::CoPlayPictureStop()
{
	// Before the host goes: the encoder hands its frames to it
	SmallerPicture::Get().Stop();
}

void StreamSession::setCoPlayOfferSmaller(bool offer)
{
	if(coplay::Host *host = CoPlayHost())
	{
		host->SetOfferSmaller(offer);
		emit CoPlayChanged();
	}
}

// ------------------------------------------------------------------ guest

static QString StepName(coplay::PictureStep step)
{
	return step == coplay::PictureStep::Smaller ? QStringLiteral("smaller") : QStringLiteral("original");
}

static QVariantMap FormatMap(const coplay::PictureFormat &f)
{
	QVariantMap m;
	m["codec"] = static_cast<int>(f.codec);
	m["width"] = f.width;
	m["height"] = f.height;
	m["fps"] = f.fps;
	m["kbps"] = static_cast<int>(f.kbps);
	return m;
}

/** As the page for browsers reads it (web/js/proto.js, readPicture), for the same words (picturewords.js). */
static QVariantMap PictureMap(const coplay::PictureState &p)
{
	static const char *const choices[] = { "auto", "original", "smaller" };
	static const char *const reasons[] = { "chosen", "smooth", "behind", "loss", "cannotDecode", "notOffered", "unavailable", "trying" };
	QVariantMap m;
	m["choice"] = QString::fromLatin1(choices[static_cast<int>(p.choice) % 3]);
	m["step"] = StepName(p.step);
	m["target"] = StepName(p.target);
	m["reason"] = QString::fromLatin1(reasons[static_cast<int>(p.reason) % 8]);
	m["offered"] = (p.flags & coplay::kPictureOffered) != 0;
	m["retryMs"] = static_cast<qint64>(p.retry_ms);
	m["original"] = FormatMap(p.original);
	m["smaller"] = FormatMap(p.smaller);
	return m;
}

void StreamSession::CoPlayPictureGuest(coplay::ClientCallbacks &callbacks)
{
	std::shared_ptr<coplay::Client> client = CoPlayClient();
	if(client)
	{
		const coplay::WelcomePayload &w = client->Welcome();
		// As the decoder was made: the console's codec on a PS5, H.264 on a PS4
		coplay_original_codec = w.stream.ps5 ? static_cast<int>(w.stream.codec) : CHIAKI_CODEC_H264;
		int unset = -1;
		coplay_decoder_codec.compare_exchange_strong(unset, coplay_original_codec.load());
	}
	// On the receiving thread
	callbacks.on_picture = [this](const coplay::PictureState &p) {
		const QVariantMap m = PictureMap(p);
		QMetaObject::invokeMethod(this, [this, m] {
			coplay_picture = m;
			emit CoPlayChanged();
		}, Qt::QueuedConnection);
	};
}

coplay::VideoCodec StreamSession::CoPlayGuestCodec() const
{
	const int codec = coplay_decoder_codec;
	return static_cast<coplay::VideoCodec>(codec < 0 ? coplay_original_codec.load() : codec);
}

void StreamSession::CoPlayGuestCodecFor(const uint8_t *config, size_t size)
{
	// On the receiving thread, before the parameter sets reach the decoder
	if(!ffmpeg_decoder || coplay_decoder_codec < 0)
		return;
	const coplay::VideoCodec original = static_cast<coplay::VideoCodec>(coplay_original_codec.load());
	const coplay::VideoCodec codec = coplay::CodecOfConfig(config, size, original);
	// An H.265 picture of the host is the original: HDR if that is
	const int wanted = codec == coplay::VideoCodec::H264 ? CHIAKI_CODEC_H264
		: (original == coplay::VideoCodec::H265Hdr ? CHIAKI_CODEC_H265_HDR : CHIAKI_CODEC_H265);
	if(wanted == coplay_decoder_codec)
		return;
	if(chiaki_ffmpeg_decoder_set_codec(ffmpeg_decoder, static_cast<ChiakiCodec>(wanted)) == CHIAKI_ERR_SUCCESS)
		coplay_decoder_codec = wanted;
}

void StreamSession::setCoPlayPictureChoice(int choice)
{
	std::shared_ptr<coplay::Client> client = CoPlayClient();
	if(!client)
		return;
	coplay::PictureRequest request = client->PictureWanted();
	request.choice = static_cast<coplay::PictureChoice>(qBound(0, choice, 2));
	client->SetPicture(request);
}

// ------------------------------------------------------------------ both

QVariantMap StreamSession::GetCoPlayPicture() const
{
	if(IsCoPlayGuest())
		return coplay_picture;
	coplay::Host *host = CoPlayHost();
	QVariantMap m;
	if(!host)
		return m;
	SmallerPicture &picture = SmallerPicture::Get();
	m["offered"] = host->OfferSmaller();
	m["running"] = picture.Running();
	m["encoder"] = QString::fromStdString(picture.Running() ? picture.Encoder() : std::string());
	int smaller = 0;
	for(const coplay::GuestInfo &g : host->Guests())
		smaller += g.picture == coplay::PictureStep::Smaller ? 1 : 0;
	m["guests"] = smaller;
	const coplay::PictureFormat f = host->SmallerFormat();
	m["width"] = f.width;
	m["height"] = f.height;
	m["kbps"] = static_cast<int>(f.kbps);
	return m;
}
