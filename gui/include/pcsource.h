// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PCSOURCE_H
#define PSRPT_PCSOURCE_H

// This computer as the game source (docs/pc-source.md): the host shares a window or a
// screen of its own computer instead of a console. What the guests get is the same as
// from a console: H.264 access units and Opus frames, which the session passes on through
// coplay::Host exactly like the console's.

#include <QList>
#include <QString>
#include <QVariantMap>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

struct AVFrame;

namespace PcSource {

/** Something on this computer whose picture can be shared. */
struct Target
{
	/**
	 * "window", "screen", "portal" (Linux: the system asks which window or screen, see
	 * PcPortal), "node" (Linux: the PipeWire stream `token` names, gamescope's in Steam Deck's
	 * Game Mode), "device" (a capture card), "test" (a moving test picture and a tone, for
	 * trying it out), or "program" (Linux: a program that plays sound, for the room's music:
	 * its name as title, its program file as app, its process as pid).
	 */
	QString kind;
	/** The window (HWND) or the screen (HMONITOR) on Windows; 0 otherwise. */
	quint64 handle = 0;
	/** The window's title, or the screen's name. */
	QString title;
	/** The program's file name ("XboxPcApp.exe"); empty for a screen. */
	QString app;
	/** The program, for sharing only its sound; 0 for a screen: then everything but this app. */
	quint32 pid = 0;
	int width = 0;
	int height = 0;
	/** The Xbox app: the room says Xbox instead of PC. */
	bool xbox = false;
	/** The window belongs to a game (see DetectGame()); games come first in the list. */
	bool game = false;
	/** "portal": what lets the system share the same window or screen again without asking. */
	QString token;

	bool Valid() const { return !kind.isEmpty(); }
	QVariantMap ToMap() const;
	static Target FromMap(const QVariantMap &map);
};

/**
 * Why this computer cannot share a game, in words for the Host page; empty if it can.
 * Windows, Linux (xdg-desktop-portal and PipeWire) and macOS (ScreenCaptureKit).
 */
QString Unsupported();

/**
 * A permission the system wants before anything can be shared (macOS: Screen Recording), in
 * words for the Host page; empty if there is none to give.
 */
QString Permission();
/** Asks for that permission: the system's question, else its settings page. */
void AskPermission();

/** What the Host page says about sharing on this system, under the list. */
QString Note();

/**
 * What the Host page says when a single window is chosen; empty if nothing. Windows 10: its own
 * yellow border around the window, which a whole screen goes without.
 */
QString WindowNote();

/**
 * The windows and screens that can be shared, the screens last. Leaves out this app's own
 * windows and windows nobody sees. With PSRPT_PC_SOURCE_TEST set, a test picture comes first,
 * on every system.
 */
QList<Target> Targets();

/**
 * Only the capture devices (capture cards, and cameras: the system cannot tell them apart),
 * for a console whose picture the guests get from a capture card.
 */
QList<Target> Devices();

/**
 * The picture the guests get of a window or screen: the shape of the window (an ultrawide
 * game stays ultrawide, 4:3 to 32:9), at most `height` lines high and never larger than the
 * window itself.
 */
void PictureSize(const Target &target, int height, int *width_out, int *height_out);

/** The bit rate for a picture of that size, in kbit/s: 15 Mbit/s for 1080p at 60, more for more. */
int BitrateFor(int width, int height, int fps);
/**
 * The most a game computer's Auto bit rate grows to on a clean link, in kbit/s (it starts at
 * BitrateFor()): 30 Mbit/s for 1080p at 60, more for more, at most 100 Mbit/s (4K at 60 and up).
 */
int AutoMaxBitrateFor(int width, int height, int fps);

/**
 * The H.264 encoder on the graphics card that PcCapture would use ("h264_videotoolbox"), or
 * empty if there is none and it would encode in software. Tried once, then remembered.
 */
std::string HardwareEncoder();

/**
 * What the graphics card encodes besides H.264 (a game computer's picture, docs/game-computer.md):
 * HEVC and AV1, and each in 10 bits for HDR. Only on the card: in software they cannot keep up
 * with a game. Tried once (each encoder opened for a moment), then remembered.
 */
struct Encoders
{
	std::string hevc;
	std::string av1;
	bool hevc_10bit = false;
	bool av1_10bit = false;
};
Encoders HardwareEncoders();

/**
 * Whether this computer can capture its screen in HDR (10 bits, BT.2020 with PQ) where the
 * screen shows HDR: a Mac with Apple silicon from macOS 15 (ScreenCaptureKit). Not Windows and
 * Linux yet (docs/game-computer.md says why).
 */
bool CanCaptureHdr();

/**
 * Whether the screen of a target shows HDR now (a Mac: an XDR or other EDR screen), and the most
 * light it gives, in cd/m² (0 where it does not say).
 */
bool HdrScreen(const Target &target, double *peak_nits = nullptr);

/** The window or screen again, by what was chosen earlier: the same handle, or the same program and title. */
Target Find(const Target &chosen);

/** A game that runs on this computer. */
struct Game
{
	/** As the room and the others see it; empty if none was found. */
	QString title;
	/** Its program. */
	QString path;
};

/**
 * Which game is shared, found the way the GamerNova client finds it: a program installed
 * where game stores put games (Steam, Epic, EA, Ubisoft, GOG, Battle.net, Riot, Xbox), or in
 * WindowsApps with the marks of a game (an Xbox GDK config, Unity's data folder, Unreal's
 * Binaries folder), and none of the launchers, browsers and tools that run beside games. The
 * name is Steam's own where Steam installed it, else the game's window title.
 *
 * A window: its own program if that is a game, else the program's name (never the title of
 * a window that is no game: that could be a document's name). A screen: the game started last.
 */
Game DetectGame(const Target &target);

} // namespace PcSource

/**
 * Pictures handed to a PcCapture from outside instead of a window or a device (Config::feed):
 * the host's own decoded game picture, for the smaller picture its guests can get. Any thread.
 */
class PcFrameFeed
{
	public:
		PcFrameFeed() = default;
		~PcFrameFeed();
		PcFrameFeed(const PcFrameFeed &) = delete;
		PcFrameFeed &operator=(const PcFrameFeed &) = delete;

		/** One picture, NV12 (BT.709, limited range); the newest replaces one not taken yet. */
		void Push(const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int width, int height);
		/** The newest picture, waiting up to timeout_ms for one; null if none came. The caller frees it. */
		AVFrame *Take(int timeout_ms);
		/** Pictures handed over so far. */
		uint64_t Count() const { return count; }

	private:
		std::mutex mutex;
		std::condition_variable changed;
		AVFrame *latest = nullptr;
		std::atomic<uint64_t> count{0};
};

/**
 * Captures the picture and the sound of a Target and encodes them for the guests: H.264
 * from the graphics card's encoder (no B-frames, steady bit rate, a key frame when asked),
 * Opus at 48 kHz stereo in frames of 10 ms, as a console sends it.
 */
class PcCapture
{
	public:
		struct Config
		{
			PcSource::Target target;
			/** The picture the guests get; the window is scaled into it, keeping its shape. */
			int width = 1920;
			int height = 1080;
			int fps = 60;
			int video_kbps = 15000;
			bool sound = true;
			/**
			 * Whose sound (the Host page's Sound; SetSound() while playing): kind "" with what is shared (a
			 * window: its program alone; a screen: everything but this app), "screen" everything on this
			 * computer but this app, a program (PcProgramSound::Programs(): "window" or "program"), "none".
			 */
			PcSource::Target sound_from;
			/** Linux: the stream the system's screen sharing gave (PcPortal::Stream); the fd stays the caller's. */
			int portal_fd = -1;
			quint32 portal_node = 0;
			/** Not null: the pictures come from here, NV12 at width x height (the target is only named). */
			std::shared_ptr<PcFrameFeed> feed;
			/**
			 * The picture's codec (a game computer's: what the app can decode, coplay::ChooseGcCodec()).
			 * HEVC and AV1 only on the graphics card; where none opens, H.264 (h264_fallback) or nothing.
			 */
			enum class Codec { H264, Hevc, Av1 };
			Codec codec = Codec::H264;
			/**
			 * HDR10 (HEVC and AV1 only): captured in 10 bits (P010), BT.2020 with PQ. Where the capture
			 * or the encoder cannot, the picture is SDR in the same codec (Hdr() says which).
			 */
			bool hdr = false;
			/** Where no encoder of `codec` opens: H.264 instead (false: Start() fails, the session keeps its codec). */
			bool h264_fallback = true;
		};

		/** Called from the capture's own threads. */
		struct Callbacks
		{
			/**
			 * One access unit, Annex B, with SPS and PPS (H.265: VPS, SPS, PPS) in front of every key
			 * frame; AV1: its OBUs, the sequence header in front of every key frame.
			 */
			std::function<void(const uint8_t *data, size_t size)> on_video;
			/** One Opus frame (480 samples, stereo, 48 kHz). */
			std::function<void(const uint8_t *data, size_t size)> on_audio;
			/** The same sound before it is encoded, 16-bit stereo at 48 kHz (for a live stream and for clips). */
			std::function<void(const int16_t *samples, size_t frames)> on_samples;
			/** The picture stopped for good (the window closed, the encoder failed). */
			std::function<void(const std::string &why)> on_error;
			std::function<void(const std::string &line)> on_log;
		};

		/** The sound the guests get: Opus as AudioHeader describes it. */
		static constexpr unsigned kAudioRate = 48000;
		static constexpr unsigned kAudioChannels = 2;
		static constexpr unsigned kAudioFrameSamples = 480;

		PcCapture(const Config &config, const Callbacks &callbacks);
		~PcCapture();
		PcCapture(const PcCapture &) = delete;
		PcCapture &operator=(const PcCapture &) = delete;

		/** Opens capture and encoder and starts the threads. */
		bool Start(std::string *error);
		void Stop();
		/** The next picture is a key frame, for a guest who has to start decoding. */
		void RequestKeyframe();
		/** The encoder in use ("h264_nvenc"), once started. */
		std::string Encoder() const;
		/**
		 * The bit rate from now on (kbit/s, 1000 to 100000), as a game computer's app asks for it
		 * (docs/game-computer.md, "Wi-Fi"). x264 takes it as it goes; the encoders on graphics cards
		 * (and Windows' own) start anew with it, which costs a key frame and a short pause: those change
		 * only for a quarter or more and at most every 10 seconds, the newest wish winning; `forced`
		 * (lower because the picture gets lost on the way) or a drop to well under two thirds after 2
		 * seconds already; `chosen` (the host picked it in the room panel) at once. From any thread.
		 */
		void SetBitrate(int kbps, bool forced = false, bool chosen = false);
		/** Another sound from now on (Config::sound_from): its capture starts anew, the picture goes on. The session's thread. */
		void SetSound(const PcSource::Target &from);
		struct Stats
		{
			/** The encoder's bit rate now (kbit/s). */
			int target_kbps = 0;
			/** A picture's time in the encoder lately, on average (microseconds; 0: not known yet). */
			int encode_us = 0;
			/** Pictures encoded in the last second. */
			int fps = 0;
			/** Times the encoder took another bit rate, and of those, started anew for it. */
			int retargets = 0;
			int restarts = 0;
		};
		Stats GetStats() const;
		/** The codec in use, once started: Config::codec, or H.264 where none of it opened. */
		Config::Codec CodecInUse() const;
		/** Whether the picture is HDR10, once started. */
		bool Hdr() const;
		/** Whether the sound is the program's alone, or everything but this app's. */
		std::string SoundSource() const;

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

/**
 * One program's sound alone, for the room's music (coplay::PacketType::Music): the program of a
 * window (Windows: its process and the ones it started; macOS: its app). As Opus in frames of
 * 20 ms, stereo, 48 kHz, in Opus' music mode at 128 kbit/s, on threads of its own from Start()
 * to Stop(). Works also while the game is a console: it has nothing to do with the picture.
 */
class PcProgramSound
{
	public:
		/** Called from the sound's own threads. */
		struct Callbacks
		{
			/** One Opus frame (960 samples, stereo, 48 kHz). */
			std::function<void(const uint8_t *data, size_t size)> on_opus;
			/** The same sound before it is encoded, 16-bit stereo at 48 kHz (for a live stream). */
			std::function<void(const int16_t *samples, size_t frames)> on_samples;
			std::function<void(const std::string &line)> on_log;
		};

		static constexpr unsigned kFrameSamples = 960;
		static constexpr int kBitrate = 128000;

		/** Why programs' sound cannot be shared here, or empty. */
		static QString Unsupported();
		/** The programs whose sound can be shared: their windows, the newest first. */
		static QList<PcSource::Target> Programs();

		PcProgramSound(const PcSource::Target &program, const Callbacks &callbacks);
		~PcProgramSound();
		PcProgramSound(const PcProgramSound &) = delete;
		PcProgramSound &operator=(const PcProgramSound &) = delete;

		void Start();
		void Stop();

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

/**
 * A microphone of this computer's that its games and voice chats can choose, "ControlTogether
 * microphone": a game computer's player speaks into the game through it (docs/game-computer.md).
 * Linux and SteamOS: a PipeWire source that is there while this object is (and goes with the
 * program, also when it ends unexpectedly). Windows and macOS have no such microphone without a
 * driver installed for it: Unsupported() says so.
 */
class PcVirtualMic
{
	public:
		/** Why there is none on this computer, in words; empty where there can be one. */
		static QString Unsupported();

		PcVirtualMic();
		~PcVirtualMic();
		PcVirtualMic(const PcVirtualMic &) = delete;
		PcVirtualMic &operator=(const PcVirtualMic &) = delete;

		bool Open(std::string *error);
		void Close();
		bool IsOpen() const;
		/** One Opus frame (48 kHz, one channel, as the app's voice chat makes them). Any thread. */
		void PushOpus(const uint8_t *data, size_t size);

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

/**
 * Linux: asks the system which window or screen to share (xdg-desktop-portal's ScreenCast),
 * in the background. The sharing lasts as long as this object. Elsewhere it does nothing.
 */
class PcPortal
{
	public:
		struct Stream
		{
			/** PipeWire's connection for the stream, for PcCapture::Config::portal_fd. */
			int fd = -1;
			quint32 node = 0;
			int width = 0;
			int height = 0;
			/** A window, not a whole screen. */
			bool window = false;
			/** For sharing the same again next time without asking (PcSource::Target::token). */
			QString token;
		};

		PcPortal();
		~PcPortal();
		PcPortal(const PcPortal &) = delete;
		PcPortal &operator=(const PcPortal &) = delete;

		/**
		 * Asks (or shares what `token` names again) and calls `done` on the main thread, with
		 * the stream or with why there is none (empty if the person cancelled).
		 */
		void Open(const QString &token, std::function<void(const Stream &stream, const QString &error)> done);

		/**
		 * Whether the desktop may be asked yet (Linux; elsewhere always). Right after Game Mode
		 * closes, the desktop has not told the system yet which one it is: the system's screen
		 * sharing, started by asking then, takes Game Mode's (gamescope's) for the whole desktop
		 * session, which shares nothing there. In Game Mode itself: yes (gamescope's is right
		 * there). Without systemd: yes.
		 */
		static bool DesktopReady(QString *why = nullptr);
		/**
		 * The system's screen sharing runs with another desktop's settings than this session's
		 * (started too early, as above): restarts it, and says so in `what`. False if it is right,
		 * or there is nothing to restart (Linux only).
		 */
		static bool RestartIfStale(QString *what = nullptr);

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

#endif // PSRPT_PCSOURCE_H
