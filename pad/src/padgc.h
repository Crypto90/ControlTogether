// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad with a game computer (docs/game-computer.md, docs/pad-helper.md): a
// computer that runs controltogether-host, found, paired with, woken and played on with the
// controller only, through co-play's game computer protocol (coplay/gamecomputer.h) as the app
// does it. In C++ with a C interface for main.c; the lines it reads and writes go through a
// PadIo, which is stdin, stdout and stderr in the program and lists in the tests.

#ifndef PAD_PADGC_H
#define PAD_PADGC_H

#include "padproto.h"

#ifdef __cplusplus
extern "C" {
#endif

// What read_line gives besides a line's length
#define PAD_LINE_EOF (-1)
#define PAD_LINE_TOO_LONG (-2)

typedef struct
{
	/** Writes one line of JSON (pad_out_end); from any thread */
	void (*emit)(PadOut *out, void *user);
	/** One line of stdin without its line end: its length, PAD_LINE_EOF or PAD_LINE_TOO_LONG. Blocks. */
	long (*read_line)(char *buf, size_t size, void *user);
	/** A line for people (stderr): level 'I', 'W', 'E' or 'V' (only with --verbose) */
	void (*log)(char level, const char *text, void *user);
	void *user;
} PadIo;

/** discover: game computers, looked for beside the consoles until pad_gc_search_stop() */
typedef struct PadGcSearch PadGcSearch;

/**
 * Starts asking (host: that address alone, else every network of this computer) every half
 * second; prints a game_computer line for each that answers, once. on_answer is called for
 * every answer (main.c ends the search early with --host). NULL if it could not even start.
 */
PadGcSearch *pad_gc_search_start(const char *host, uint16_t port, const PadIo *io, void (*on_answer)(void *user),
	void *answer_user);
/** Stops it and frees it; nothing is printed after it returns */
void pad_gc_search_stop(PadGcSearch *search);

/** pair: asks it to show a PIN, reads the PIN from stdin, prints the keys. Returns the exit code. */
int pad_gc_pair(const PadArgs *args, const PadIo *io);
/** wake --target gc: the magic packets. Returns the exit code. */
int pad_gc_wake(const PadArgs *args, const PadIo *io);
/** play --target gc: the session, until stopped or ended. Returns the exit code. */
int pad_gc_play(const PadArgs *args, const PadIo *io, const char *version);

/** How a game computer names this program: "CryptoPad on <this computer's name>" */
void pad_gc_app_name(char *out, size_t size);

#ifdef __cplusplus
}

// For the tests (test/pad_gc.cpp): what the session sends and what it prints

namespace coplay {
struct PadState;
struct GameComputerInfo;
enum class GcByeReason : uint8_t;
}

/** A controller state as the app passes it to a game computer (StreamSession's ToPad) */
coplay::PadState PadGcPadState(const ChiakiControllerState &state);
/** The discover line of a game computer that answered */
void PadGcInfoLine(const coplay::GameComputerInfo &info, PadOut *out);

/** How a session with a game computer ended, or did not start */
enum class PadGcEnd
{
	Stopped, // from stdin
	GcStopped, // the game computer stopped: its service, or it went to sleep
	GcEnded, // it ended the session (without saying why)
	SharingEnded, // its picture stopped for good
	NotPaired, // it does not know this app (any more)
	TakenOver, // another app took over
	ConnectionLost, // nothing arrived for a while
	NoAnswer, // nothing answered at the address
	VersionMismatch,
	CannotShare, // it could not start its picture
	StartTimeout, // it did not start in time (or nobody chose what to share on its screen)
	ConnectFailed // anything else
};

const char *PadGcEndCode(PadGcEnd end);
const char *PadGcEndText(PadGcEnd end);
/** Whether the session ended as it should (exit 0) or with an error (exit 1) */
bool PadGcEndIsError(PadGcEnd end);
PadGcEnd PadGcEndOfBye(coplay::GcByeReason reason);
#endif

#endif // PAD_PADGC_H
