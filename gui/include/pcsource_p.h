// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PCSOURCE_P_H
#define PSRPT_PCSOURCE_P_H

// What pcsource.cpp (the encoders, Windows) and the other systems' parts
// (pcsource_linux.cpp, pcsource_mac.mm) share. Not for the rest of the app.

#include "pcsource.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

/** Where the pictures come from. Next() runs on the capture thread only. */
class PcFrameSource
{
	public:
		virtual ~PcFrameSource() = default;
		/**
		 * The next picture, or null if none came for a while (the picture did not change).
		 * Sets *ended (and *error) once no picture will ever come again.
		 */
		virtual AVFrame *Next(bool *ended, std::string *error) = 0;
		/** The graphics card's frames the pictures are in, or null for pictures in memory. */
		virtual AVBufferRef *HwFrames() const { return nullptr; }
};

/** Takes 16-bit stereo samples at 48 kHz, from any thread. */
using PcSamples = std::function<void(const int16_t *samples, size_t frames)>;

/** The sound of what is shared, while it lives. */
class PcSoundSource
{
	public:
		virtual ~PcSoundSource() = default;
};

/** Whose sound is shared, in words for the log ("the game's own sound"). */
struct PcSoundInfo
{
	std::string what;
};

/** Where a virtual microphone's sound goes (PcVirtualMic): 16-bit samples, one channel, 48 kHz. */
class PcMicSink
{
	public:
		virtual ~PcMicSink() = default;
		/** From any thread; silence where none come. */
		virtual void Push(const int16_t *samples, size_t count) = 0;
};

namespace PcSource {

/** Whether a program is a game, by where it is installed (the GamerNova client's rules). */
bool LooksLikeGame(const QString &program);
/** Steam's name for a game it installed, from the manifest of its install folder; empty if none of Steam's. */
QString SteamName(const QString &program);
/** Steam's name for a game by its app id, from the manifests of all Steam libraries; empty if not found. */
QString SteamNameById(const QString &steam_root, const QString &app_id);
/** A game's window title as a name, without what games add in brackets. */
QString TitleAsName(const QString &title);

} // namespace PcSource

/** Capture devices: capture cards, and whatever else the system lists as a camera (pcdevice.cpp). */
namespace PcDevice {
/** Whether this build can use them (Qt Multimedia). */
bool Supported();
QList<PcSource::Target> Targets();
/** The device again, by its id, else by its name. */
PcSource::Target Find(const PcSource::Target &chosen);
/** Its pictures, scaled into NV12 or I420; *description says what the device sends, for the log. */
std::unique_ptr<PcFrameSource> OpenVideo(const PcCapture::Config &config, AVPixelFormat format, std::string *error,
	std::string *description);
/** The sound input of the same name (a capture card's sound), as 16-bit stereo at 48 kHz. */
std::unique_ptr<PcSoundSource> OpenSound(const PcCapture::Config &config, PcSamples samples, PcSoundInfo *info, std::string *error);
} // namespace PcDevice

#if defined(__linux__)
namespace PcLinux {
QString Unsupported();
/** Whether this user's gamescope runs (Steam Deck's Game Mode): its picture is a target ("node"). */
bool GamescopeRunning();
QList<PcSource::Target> Targets();
PcSource::Game DetectGame(const PcSource::Target &target);
/**
 * The picture of a stream the system's screen sharing gave (Config::portal_fd and portal_node),
 * or of the PipeWire node a "node" target names (gamescope's).
 */
std::unique_ptr<PcFrameSource> OpenVideo(const PcCapture::Config &config, AVPixelFormat format, std::string *error);
/**
 * The game's own sound, else every program's but this app's and voice chats'; for a "program"
 * target (the room's music) that program's alone.
 */
std::unique_ptr<PcSoundSource> OpenSound(const PcCapture::Config &config, PcSamples samples, PcSoundInfo *info, std::string *error);
/** The programs that play sound right now, as "program" targets (PcProgramSound). */
QList<PcSource::Target> SoundPrograms();
/** Why a program's sound cannot be shared here (no PipeWire), or empty. */
QString SoundUnsupported();
/** A PipeWire source ("Audio/Source") that plays what is pushed into it, while it lives. */
std::unique_ptr<PcMicSink> OpenMic(std::string *error);
} // namespace PcLinux
#endif

#if defined(__APPLE__)
namespace PcMac {
QString Unsupported();
QString Permission();
void AskPermission();
QList<PcSource::Target> Targets();
PcSource::Game DetectGame(const PcSource::Target &target);
/**
 * A window or a screen through ScreenCaptureKit, scaled by the system, in NV12; in P010 (HDR10:
 * BT.2020 with PQ) where CanCaptureHdr().
 */
std::unique_ptr<PcFrameSource> OpenVideo(const PcCapture::Config &config, AVPixelFormat format, std::string *error);
/** ScreenCaptureKit captures in HDR: macOS 15 on Apple silicon. */
bool CanCaptureHdr();
/** Whether the target's screen shows HDR (an EDR screen), and how bright it gets. */
bool HdrScreen(const PcSource::Target &target, double *peak_nits);
/** The program's own sound (a window), or everything but this app's (a screen). */
std::unique_ptr<PcSoundSource> OpenSound(const PcCapture::Config &config, PcSamples samples, PcSoundInfo *info, std::string *error);
} // namespace PcMac
#endif

#endif // PSRPT_PCSOURCE_P_H
