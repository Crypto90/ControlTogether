// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: what the sessions hand to clips (ctclip.cpp) by themselves. The picture and the sounds come
// with the live stream's taps (ctlive.cpp), webcams and who is there from the sessions. While clips are off,
// nothing is kept but what still holds when they are switched on: the parameter sets, who is there.

#ifndef CTCLIP_INTERNAL_H
#define CTCLIP_INTERNAL_H

#include "ctclip.h"

#include <coplay/blob.h>
#include <coplay/clip.h>

#include <cstdint>
#include <functional>
#include <vector>

namespace ctclip {

/** One player in the session now. */
struct Who
{
	coplay::ClipPerson person;
	/** Their webcam is on. */
	bool camera = false;
	/** Their own picture, or none. */
	coplay::BlobRef avatar;
	/** Their controller as everybody sees it, what they wear ("plate:<id>", "entrance:<id>"). */
	coplay::ControllerKind controller = coplay::ControllerKind::None;
	coplay::PlayerLook look;
	std::vector<std::string> wears;
};

void VideoConfig(int codec, int width, int height, const uint8_t *data, size_t size);
void Video(const uint8_t *data, size_t size, bool key);
/** The picture's session is gone: another one's parameter sets are its own. */
void VideoGone();
/** A part of the stream's sound (CT_LIVE_*): the game, a player's voice, the own microphone; the rest is not in clips. */
void Sound(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate);
/** Who is here now; `file` fetches a player's own picture or skin, or nothing while it is on its way. */
void People(const std::vector<Who> &people, const std::function<coplay::BlobData(const coplay::BlobRef &)> &file);
/** What everybody presses now (a host's inputs, a guest's), or oneself alone. */
void Pads(const coplay::InputsSnapshot &inputs);
void OwnPad(const coplay::PadState &pad);
void Emote(const coplay::Emote &emote);
/** Whether clips are kept: then a guest asks for the others' presses too. */
bool On();
void PeopleGone();
void Cam(int slot, const uint8_t *jpeg, size_t size);
/** One's own webcam. */
void OwnCam(const uint8_t *jpeg, size_t size);

/** {"clip":{"slot","seconds"}} for ct_callbacks.emote: the display says who saved a clip. */
std::string NewsJson(const coplay::ClipNews &news);

} // namespace ctclip

#endif
