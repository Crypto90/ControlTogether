// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A build without the console library (CTMOBILE_CONSOLE off): one's own console is not there.

#include "ctmobile.h"
#include "ctinternal.h"

#include <cstring>

namespace {
void Say(const char *text, char *out, size_t size)
{
	if(!out || !size)
		return;
	std::strncpy(out, text, size - 1);
	out[size - 1] = '\0';
}
} // namespace

extern "C" {

ct_finder *ct_finder_new(const char *, void (*)(void *, const char *), void *) { return nullptr; }
ct_finder *ct_finder_new_each(const char *, void (*)(void *, const char *), void *) { return nullptr; }
int ct_finder_blocked(ct_finder *) { return 0; }
void ct_finder_free(ct_finder *) {}

int ct_console_register(const char *, int, int, const char *, const char *, char *, size_t, char *error, size_t error_size)
{
	Say("This build plays no console of its own.", error, error_size);
	return 0;
}

int ct_console_wake(const char *, int, const char *) { return 0; }

ct_console *ct_console_new(const char *, int, const char *, int, int, int, const ct_callbacks *, char *error, size_t error_size)
{
	Say("This build plays no console of its own.", error, error_size);
	return nullptr;
}

int ct_console_start(ct_console *) { return 0; }
void ct_console_set_pad(ct_console *, const ct_pad *) {}
void ct_console_login_pin(ct_console *, const char *) {}
void ct_console_request_keyframe(ct_console *) {}
void ct_console_sleep(ct_console *) {}
void ct_console_stats_json(ct_console *, char *out, size_t out_size) { Say("{}", out, out_size); }
void ct_console_free(ct_console *) {}

void ct_psn_ca_file(const char *) {}
void ct_psn_client_duid(char *out, size_t out_size) { Say("", out, out_size); }

int ct_psn_consoles(const char *, char *out, size_t out_size, char *error, size_t error_size)
{
	Say("[]", out, out_size);
	Say("This build plays no console of its own.", error, error_size);
	return 0;
}

ct_console *ct_console_new_psn(const char *, const char *, const char *, int, int, int, int, const ct_callbacks *, char *error,
	size_t error_size)
{
	Say("This build plays no console of its own.", error, error_size);
	return nullptr;
}

int ct_console_connect(ct_console *, char *error, size_t error_size)
{
	Say("This build plays no console of its own.", error, error_size);
	return 0;
}

void ct_console_cancel(ct_console *) {}

void ct_console_set_bitrate(ct_console *, int) {}
void ct_console_set_link(ct_console *, int, int) {}
void ct_console_wake_first(ct_console *) {}
void ct_console_set_mic(ct_console *, int, int) {}
void ct_console_mic(ct_console *, const int16_t *, size_t, int) {}

int ct_console_register_psn(const char *, const char *, const char *, int, const char *, char *out, size_t out_size, char *error,
	size_t error_size)
{
	Say("", out, out_size);
	Say("This build plays no console of its own.", error, error_size);
	return 0;
}

} // extern "C"

namespace ctinternal {
void ConsoleShare(ct_console *, coplay::Host *) {}
void ConsoleMixed(ct_console *, const coplay::PadState &) {}
void ConsoleKeyframe(ct_console *) {}
coplay::StreamInfo ConsoleStream(ct_console *) { return {}; }
} // namespace ctinternal
