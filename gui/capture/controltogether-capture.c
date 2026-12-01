// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * controltogether-capture: KDE Plasma's own screen sharing (KWin's zkde_screencast_unstable_v1)
 * for ControlTogether, without the question of the system's screen sharing on the computer's own
 * screen (docs/game-computer.md, "What it shares on Linux"). A game computer has nobody at its
 * screen: what it shares is chosen in the app.
 *
 * A program of its own, small and with nothing but the C library and libwayland-client, because
 * KWin before Plasma 6.8 lets only programs listed in a desktop file (X-KDE-Wayland-Interfaces,
 * matched by the program's path) use these interfaces: the service and the app run from an
 * AppImage under a new /tmp/.mount_* path each time, so they copy this program to a fixed place
 * (~/.local/share/controltogether/) and list it there (pckwin.cpp). Plasma 6.8 and later let every
 * program outside a Flatpak or Snap use them.
 *
 *   controltogether-capture list
 *       What there is to share, one line each (fields separated by tabs), then "end":
 *         kwin  SCREENCAST_VERSION  WINDOW_MANAGEMENT_VERSION
 *         screen  NAME  WIDTH  HEIGHT  X  Y  MAIN(0/1)  DESCRIPTION
 *         window  UUID  PID  WIDTH  HEIGHT  STATE  APP_ID  TITLE
 *       or one line "none  WHY" (no-wayland, no-screencast, untrusted) and exit code 2.
 *
 *   controltogether-capture stream screen [NAME]           a screen (without NAME: the main one)
 *   controltogether-capture stream window UUID             a window
 *   controltogether-capture stream virtual NAME W H SCALE  a screen of its own, W x H pixels
 *       "node  ID" (and before it "serial  SERIAL" where KWin says it) once the PipeWire stream is
 *       there; the stream lasts until standard input closes (the program that started this one
 *       went) or KWin ends it ("closed", or "failed  WHY" if it never started).
 *
 * The Wayland display: WAYLAND_DISPLAY, else (or where that one has no KWin) each wayland-N in
 * XDG_RUNTIME_DIR. A game computer's service is started by systemd, where these may be missing
 * or old after Steam's Game Mode and the desktop changed places.
 */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <wayland-client.h>

#include "kde-output-order-v1-client-protocol.h"
#include "plasma-window-management-client-protocol.h"
#include "zkde-screencast-unstable-v1-client-protocol.h"

#define MAX_OUTPUTS 16
#define MAX_WINDOWS 256

struct output
{
	struct wl_output *wl;
	uint32_t global;
	int version;
	char name[64];
	char description[256];
	char make[128];
	char model[128];
	int x, y;
	int width, height;
	int done;
};

struct window
{
	struct org_kde_plasma_window *pw;
	char uuid[64];
	char title[512];
	char app_id[256];
	uint32_t state;
	uint32_t pid;
	int width, height;
	int ready;
	int gone;
};

static struct
{
	struct wl_display *display;
	struct wl_registry *registry;
	struct zkde_screencast_unstable_v1 *screencast;
	uint32_t screencast_version;
	struct org_kde_plasma_window_management *wm;
	uint32_t wm_global;
	uint32_t wm_version;
	struct kde_output_order_v1 *order;
	int order_done;
	char main_output[64];
	int order_collecting;
	int kde_seen;
	struct output outputs[MAX_OUTPUTS];
	int output_count;
	struct window windows[MAX_WINDOWS];
	int window_count;

	struct zkde_screencast_stream_unstable_v1 *stream;
	int stream_ended;
} g;

static void say(const char *line)
{
	fputs(line, stdout);
	fputc('\n', stdout);
	fflush(stdout);
}

/** A text for one field of a line: no tabs, no line breaks. */
static void clean(char *text)
{
	for(char *c = text; *c; c++)
	{
		if(*c == '\t' || *c == '\n' || *c == '\r')
			*c = ' ';
	}
}

static void copy_text(char *to, size_t size, const char *from)
{
	snprintf(to, size, "%s", from ? from : "");
	clean(to);
}

// ------------------------------------------------------------------ screens

static void output_geometry(void *data, struct wl_output *wl, int32_t x, int32_t y, int32_t pw, int32_t ph,
		int32_t subpixel, const char *make, const char *model, int32_t transform)
{
	(void)wl; (void)pw; (void)ph; (void)subpixel; (void)transform;
	struct output *o = data;
	o->x = x;
	o->y = y;
	copy_text(o->make, sizeof(o->make), make);
	copy_text(o->model, sizeof(o->model), model);
}

static void output_mode(void *data, struct wl_output *wl, uint32_t flags, int32_t width, int32_t height, int32_t refresh)
{
	(void)wl; (void)refresh;
	struct output *o = data;
	if(flags & WL_OUTPUT_MODE_CURRENT)
	{
		o->width = width;
		o->height = height;
	}
}

static void output_done(void *data, struct wl_output *wl)
{
	(void)wl;
	((struct output *)data)->done = 1;
}

static void output_scale(void *data, struct wl_output *wl, int32_t factor)
{
	(void)data; (void)wl; (void)factor;
}

static void output_name(void *data, struct wl_output *wl, const char *name)
{
	(void)wl;
	struct output *o = data;
	copy_text(o->name, sizeof(o->name), name);
}

static void output_description(void *data, struct wl_output *wl, const char *description)
{
	(void)wl;
	struct output *o = data;
	copy_text(o->description, sizeof(o->description), description);
}

/*
 * wl_output's events up to version 4 (name and description), whatever version of the headers
 * this is built with: wayland's before 1.20 stop at version 3. Bound at 4 only where the
 * system's libwayland-client knows 4 too (wl_output_interface.version).
 */
struct output_listener_v4
{
	void (*geometry)(void *, struct wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t);
	void (*mode)(void *, struct wl_output *, uint32_t, int32_t, int32_t, int32_t);
	void (*done)(void *, struct wl_output *);
	void (*scale)(void *, struct wl_output *, int32_t);
	void (*name)(void *, struct wl_output *, const char *);
	void (*description)(void *, struct wl_output *, const char *);
};

static const struct output_listener_v4 output_listener = {
	.geometry = output_geometry,
	.mode = output_mode,
	.done = output_done,
	.scale = output_scale,
	.name = output_name,
	.description = output_description,
};

// ------------------------------------------------------------------ the order of the screens (the first is the main one)

static void order_output(void *data, struct kde_output_order_v1 *order, const char *name)
{
	(void)data; (void)order;
	if(!g.order_collecting)
	{
		g.order_collecting = 1;
		copy_text(g.main_output, sizeof(g.main_output), name);
	}
}

static void order_done(void *data, struct kde_output_order_v1 *order)
{
	(void)data; (void)order;
	g.order_collecting = 0;
	g.order_done = 1;
}

static const struct kde_output_order_v1_listener order_listener = {
	.output = order_output,
	.done = order_done,
};

// ------------------------------------------------------------------ windows

static struct window *window_of(void *data)
{
	return data;
}

static void w_title(void *data, struct org_kde_plasma_window *pw, const char *title)
{
	(void)pw;
	copy_text(window_of(data)->title, sizeof(window_of(data)->title), title);
}

static void w_app_id(void *data, struct org_kde_plasma_window *pw, const char *app_id)
{
	(void)pw;
	copy_text(window_of(data)->app_id, sizeof(window_of(data)->app_id), app_id);
}

static void w_state(void *data, struct org_kde_plasma_window *pw, uint32_t flags)
{
	(void)pw;
	window_of(data)->state = flags;
}

static void w_virtual_desktop(void *data, struct org_kde_plasma_window *pw, int32_t number)
{
	(void)data; (void)pw; (void)number;
}

static void w_icon_name(void *data, struct org_kde_plasma_window *pw, const char *name)
{
	(void)data; (void)pw; (void)name;
}

static void w_unmapped(void *data, struct org_kde_plasma_window *pw)
{
	(void)pw;
	window_of(data)->gone = 1;
}

static void w_initial_state(void *data, struct org_kde_plasma_window *pw)
{
	(void)pw;
	window_of(data)->ready = 1;
}

static void w_parent(void *data, struct org_kde_plasma_window *pw, struct org_kde_plasma_window *parent)
{
	(void)data; (void)pw; (void)parent;
}

static void w_geometry(void *data, struct org_kde_plasma_window *pw, int32_t x, int32_t y, uint32_t width, uint32_t height)
{
	(void)pw; (void)x; (void)y;
	window_of(data)->width = (int)width;
	window_of(data)->height = (int)height;
}

static void w_icon_changed(void *data, struct org_kde_plasma_window *pw)
{
	(void)data; (void)pw;
}

static void w_pid(void *data, struct org_kde_plasma_window *pw, uint32_t pid)
{
	(void)pw;
	window_of(data)->pid = pid;
}

static void w_text(void *data, struct org_kde_plasma_window *pw, const char *text)
{
	(void)data; (void)pw; (void)text;
}

static void w_menu(void *data, struct org_kde_plasma_window *pw, const char *service, const char *path)
{
	(void)data; (void)pw; (void)service; (void)path;
}

static void w_resource_name(void *data, struct org_kde_plasma_window *pw, const char *name)
{
	(void)pw;
	// The program's own name where the window has no app id (X11 programs)
	struct window *w = window_of(data);
	if(!w->app_id[0])
		copy_text(w->app_id, sizeof(w->app_id), name);
}

static void w_client_geometry(void *data, struct org_kde_plasma_window *pw, int32_t x, int32_t y, uint32_t width, uint32_t height)
{
	(void)pw; (void)x; (void)y;
	window_of(data)->width = (int)width;
	window_of(data)->height = (int)height;
}

static void w_mapped(void *data, struct org_kde_plasma_window *pw)
{
	(void)data; (void)pw;
}

static const struct org_kde_plasma_window_listener window_listener = {
	.title_changed = w_title,
	.app_id_changed = w_app_id,
	.state_changed = w_state,
	.virtual_desktop_changed = w_virtual_desktop,
	.themed_icon_name_changed = w_icon_name,
	.unmapped = w_unmapped,
	.initial_state = w_initial_state,
	.parent_window = w_parent,
	.geometry = w_geometry,
	.icon_changed = w_icon_changed,
	.pid_changed = w_pid,
	.virtual_desktop_entered = w_text,
	.virtual_desktop_left = w_text,
	.application_menu = w_menu,
	.activity_entered = w_text,
	.activity_left = w_text,
	.resource_name_changed = w_resource_name,
	.client_geometry = w_client_geometry,
	.mapped = w_mapped,
};

static void wm_show_desktop(void *data, struct org_kde_plasma_window_management *wm, uint32_t state)
{
	(void)data; (void)wm; (void)state;
}

static void wm_window(void *data, struct org_kde_plasma_window_management *wm, uint32_t id)
{
	(void)data; (void)wm; (void)id;
}

static void wm_stacking(void *data, struct org_kde_plasma_window_management *wm, struct wl_array *ids)
{
	(void)data; (void)wm; (void)ids;
}

static void wm_stacking_uuid(void *data, struct org_kde_plasma_window_management *wm, const char *uuids)
{
	(void)data; (void)wm; (void)uuids;
}

static void wm_window_with_uuid(void *data, struct org_kde_plasma_window_management *wm, uint32_t id, const char *uuid)
{
	(void)data; (void)id;
	if(g.window_count >= MAX_WINDOWS || !uuid)
		return;
	struct window *w = &g.windows[g.window_count++];
	memset(w, 0, sizeof(*w));
	copy_text(w->uuid, sizeof(w->uuid), uuid);
	w->pw = org_kde_plasma_window_management_get_window_by_uuid(wm, uuid);
	if(w->pw)
		org_kde_plasma_window_add_listener(w->pw, &window_listener, w);
}

static void wm_stacking_2(void *data, struct org_kde_plasma_window_management *wm)
{
	(void)data; (void)wm;
}

static const struct org_kde_plasma_window_management_listener wm_listener = {
	.show_desktop_changed = wm_show_desktop,
	.window = wm_window,
	.stacking_order_changed = wm_stacking,
	.stacking_order_uuid_changed = wm_stacking_uuid,
	.window_with_uuid = wm_window_with_uuid,
	.stacking_order_changed_2 = wm_stacking_2,
};

// ------------------------------------------------------------------ the globals

static uint32_t min_u32(uint32_t a, uint32_t b)
{
	return a < b ? a : b;
}

static void registry_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
	(void)data;
	// KWin's interfaces that every program may use: KWin is there, whether or not it lets this one share
	if(!strncmp(interface, "org_kde_kwin_", 13) || !strncmp(interface, "kde_output_device", 17) || !strcmp(interface, "org_kde_plasma_shell"))
		g.kde_seen = 1;
	if(!strcmp(interface, zkde_screencast_unstable_v1_interface.name))
	{
		// Up to the version this program knows (6: the stream's PipeWire serial)
		g.screencast_version = min_u32(version, 6);
		g.screencast = wl_registry_bind(registry, name, &zkde_screencast_unstable_v1_interface, g.screencast_version);
	}
	else if(!strcmp(interface, org_kde_plasma_window_management_interface.name))
	{
		// Bound in list only (a stream needs none). 16: windows by uuid with their program's name
		g.wm_global = name;
		g.wm_version = min_u32(version, 16);
	}
	else if(!strcmp(interface, kde_output_order_v1_interface.name))
	{
		g.order = wl_registry_bind(registry, name, &kde_output_order_v1_interface, 1);
		kde_output_order_v1_add_listener(g.order, &order_listener, NULL);
	}
	else if(!strcmp(interface, wl_output_interface.name) && g.output_count < MAX_OUTPUTS)
	{
		struct output *o = &g.outputs[g.output_count++];
		memset(o, 0, sizeof(*o));
		o->global = name;
		o->version = (int)min_u32(min_u32(version, 4), (uint32_t)wl_output_interface.version);
		o->wl = wl_registry_bind(registry, name, &wl_output_interface, (uint32_t)o->version);
		wl_proxy_add_listener((struct wl_proxy *)o->wl, (void (**)(void))&output_listener, o);
	}
}

static void registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
	(void)data; (void)registry; (void)name;
}

static const struct wl_registry_listener registry_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static void reset_globals(void)
{
	for(int i = 0; i < g.output_count; i++)
	{
		if(g.outputs[i].wl)
			wl_output_destroy(g.outputs[i].wl);
	}
	if(g.screencast)
		zkde_screencast_unstable_v1_destroy(g.screencast);
	for(int i = 0; i < g.window_count; i++)
	{
		if(g.windows[i].pw)
			org_kde_plasma_window_destroy(g.windows[i].pw);
	}
	if(g.wm)
		org_kde_plasma_window_management_destroy(g.wm);
	if(g.order)
		kde_output_order_v1_destroy(g.order);
	if(g.registry)
		wl_registry_destroy(g.registry);
	if(g.display)
		wl_display_disconnect(g.display);
	memset(&g, 0, sizeof(g));
}

/** Connects to one display and learns its globals; 1 if it offers KWin's screen sharing. */
static int try_display(const char *name)
{
	reset_globals();
	g.display = wl_display_connect(name);
	if(!g.display)
		return 0;
	g.registry = wl_display_get_registry(g.display);
	wl_registry_add_listener(g.registry, &registry_listener, NULL);
	// The globals, then what the screens and the order say about themselves
	if(wl_display_roundtrip(g.display) < 0 || wl_display_roundtrip(g.display) < 0)
		return 0;
	return g.screencast != NULL;
}

/** 0 no display at all, 1 KWin's screen sharing, 2 a display without it, 3 KWin that hides it from this program. */
static int connect_kwin(void)
{
	int seen_display = 0, seen_kde = 0;
	const char *wanted = getenv("WAYLAND_DISPLAY");
	if(wanted && *wanted)
	{
		if(try_display(wanted))
			return 1;
		seen_display |= g.display != NULL;
		seen_kde |= g.kde_seen;
	}
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	DIR *dir = runtime ? opendir(runtime) : NULL;
	if(dir)
	{
		struct dirent *e;
		while((e = readdir(dir)))
		{
			// wayland-0, wayland-1: not their locks, not gamescope's
			const char *n = e->d_name;
			if(strncmp(n, "wayland-", 8) || !n[8] || strspn(n + 8, "0123456789") != strlen(n + 8))
				continue;
			if(wanted && !strcmp(wanted, n))
				continue;
			if(try_display(n))
			{
				closedir(dir);
				return 1;
			}
			seen_display |= g.display != NULL;
			seen_kde |= g.kde_seen;
		}
		closedir(dir);
	}
	reset_globals();
	return seen_kde ? 3 : seen_display ? 2 : 0;
}

static int refused(int why)
{
	say(why == 3 ? "none\tuntrusted" : why == 2 ? "none\tno-screencast" : "none\tno-wayland");
	return 2;
}

// ------------------------------------------------------------------ list

static const struct output *main_output(void)
{
	if(g.main_output[0])
	{
		for(int i = 0; i < g.output_count; i++)
		{
			if(!strcmp(g.outputs[i].name, g.main_output))
				return &g.outputs[i];
		}
	}
	// Without KDE's order: the one in the top left corner, else the first
	for(int i = 0; i < g.output_count; i++)
	{
		if(g.outputs[i].x == 0 && g.outputs[i].y == 0)
			return &g.outputs[i];
	}
	return g.output_count ? &g.outputs[0] : NULL;
}

static int run_list(void)
{
	const int how = connect_kwin();
	if(how != 1)
		return refused(how);
	// The window list, where KWin offers it to this program
	if(g.wm_global && g.wm_version >= 13)
	{
		g.wm = wl_registry_bind(g.registry, g.wm_global, &org_kde_plasma_window_management_interface, g.wm_version);
		org_kde_plasma_window_management_add_listener(g.wm, &wm_listener, NULL);
		// The windows, then each window's state up to its initial_state
		wl_display_roundtrip(g.display);
		wl_display_roundtrip(g.display);
		wl_display_roundtrip(g.display);
	}
	char line[2048];
	snprintf(line, sizeof(line), "kwin\t%u\t%u", g.screencast_version, g.wm ? g.wm_version : 0);
	say(line);
	const struct output *m = main_output();
	for(int i = 0; i < g.output_count; i++)
	{
		const struct output *o = &g.outputs[i];
		char description[300];
		if(o->description[0])
			snprintf(description, sizeof(description), "%s", o->description);
		else
			snprintf(description, sizeof(description), "%s %s", o->make, o->model);
		clean(description);
		snprintf(line, sizeof(line), "screen\t%s\t%d\t%d\t%d\t%d\t%d\t%s", o->name[0] ? o->name : "?",
			o->width, o->height, o->x, o->y, o == m ? 1 : 0, description);
		say(line);
	}
	for(int i = 0; i < g.window_count; i++)
	{
		const struct window *w = &g.windows[i];
		if(w->gone || !w->uuid[0])
			continue;
		snprintf(line, sizeof(line), "window\t%s\t%u\t%d\t%d\t%u\t%s\t%s", w->uuid, w->pid, w->width, w->height,
			w->state, w->app_id, w->title);
		say(line);
	}
	say("end");
	return 0;
}

// ------------------------------------------------------------------ stream

static void stream_closed(void *data, struct zkde_screencast_stream_unstable_v1 *s)
{
	(void)data; (void)s;
	say("closed");
	g.stream_ended = 1;
}

static void stream_created(void *data, struct zkde_screencast_stream_unstable_v1 *s, uint32_t node)
{
	(void)data; (void)s;
	char line[64];
	snprintf(line, sizeof(line), "node\t%u", node);
	say(line);
}

static void stream_failed(void *data, struct zkde_screencast_stream_unstable_v1 *s, const char *error)
{
	(void)data; (void)s;
	char line[600];
	snprintf(line, sizeof(line), "failed\t%s", error ? error : "");
	clean(line + 7);
	say(line);
	g.stream_ended = 1;
}

static void stream_serial(void *data, struct zkde_screencast_stream_unstable_v1 *s, uint32_t hi, uint32_t low)
{
	(void)data; (void)s;
	char line[64];
	snprintf(line, sizeof(line), "serial\t%llu", ((unsigned long long)hi << 32) | low);
	say(line);
}

static const struct zkde_screencast_stream_unstable_v1_listener stream_listener = {
	.closed = stream_closed,
	.created = stream_created,
	.failed = stream_failed,
	.serial = stream_serial,
};

/**
 * The mouse pointer beside the picture (PipeWire's SPA_META_Cursor), drawn in by whoever takes the
 * stream (gui/include/pccursor.h). Drawn in by KWin ("embedded", 2), it moves only when something
 * else on the screen changes: KWin 6.8 sends no new picture for the pointer alone then (3 to 4
 * pictures a second while only the pointer moved). As metadata it comes on its own whenever it moves.
 */
#define POINTER_METADATA 4

static int run_stream(int argc, char **argv)
{
	if(argc < 1)
	{
		say("failed\tnothing named to share");
		return 1;
	}
	const int how = connect_kwin();
	if(how != 1)
		return refused(how);
	const char *kind = argv[0];
	if(!strcmp(kind, "screen"))
	{
		const struct output *o = NULL;
		if(argc >= 2 && argv[1][0])
		{
			for(int i = 0; i < g.output_count; i++)
			{
				if(!strcmp(g.outputs[i].name, argv[1]))
					o = &g.outputs[i];
			}
			if(!o)
			{
				say("failed\tthat screen is not there");
				return 1;
			}
		}
		else
			o = main_output();
		if(!o)
		{
			say("failed\tthere is no screen");
			return 1;
		}
		g.stream = zkde_screencast_unstable_v1_stream_output(g.screencast, o->wl, POINTER_METADATA);
	}
	else if(!strcmp(kind, "window") && argc >= 2)
		g.stream = zkde_screencast_unstable_v1_stream_window(g.screencast, argv[1], POINTER_METADATA);
	else if(!strcmp(kind, "virtual") && argc >= 5)
	{
		const int width = atoi(argv[2]), height = atoi(argv[3]);
		const double scale = atof(argv[4]) > 0 ? atof(argv[4]) : 1.0;
		if(width < 16 || height < 16 || width > 16384 || height > 16384)
		{
			say("failed\tno such size");
			return 1;
		}
		if(g.screencast_version >= 4)
			g.stream = zkde_screencast_unstable_v1_stream_virtual_output_with_description(g.screencast, argv[1],
				"ControlTogether", width, height, wl_fixed_from_double(scale), POINTER_METADATA);
		else if(g.screencast_version >= 2)
			g.stream = zkde_screencast_unstable_v1_stream_virtual_output(g.screencast, argv[1], width, height,
				wl_fixed_from_double(scale), POINTER_METADATA);
		else
		{
			say("failed\tthis KWin makes no screens of their own");
			return 1;
		}
	}
	else
	{
		say("failed\tnothing named to share");
		return 1;
	}
	zkde_screencast_stream_unstable_v1_add_listener(g.stream, &stream_listener, NULL);
	wl_display_flush(g.display);

	// Until KWin ends the stream, or whoever started this program closes its end (or goes)
	struct pollfd fds[2];
	fds[0].fd = wl_display_get_fd(g.display);
	fds[0].events = POLLIN;
	fds[1].fd = STDIN_FILENO;
	fds[1].events = POLLIN;
	while(!g.stream_ended)
	{
		while(wl_display_prepare_read(g.display) != 0)
			wl_display_dispatch_pending(g.display);
		if(g.stream_ended)
		{
			wl_display_cancel_read(g.display);
			break;
		}
		wl_display_flush(g.display);
		if(poll(fds, 2, -1) < 0)
		{
			wl_display_cancel_read(g.display);
			if(errno == EINTR)
				continue;
			break;
		}
		if(fds[0].revents & (POLLIN | POLLERR | POLLHUP))
		{
			if(wl_display_read_events(g.display) < 0)
			{
				say("closed");
				break;
			}
			wl_display_dispatch_pending(g.display);
		}
		else
			wl_display_cancel_read(g.display);
		if(fds[1].revents & (POLLIN | POLLHUP | POLLERR))
		{
			char buffer[256];
			const ssize_t got = read(STDIN_FILENO, buffer, sizeof(buffer));
			if(got <= 0)
				break; // its end closed: the stream ends with this program
		}
	}
	if(g.stream && !g.stream_ended)
		zkde_screencast_stream_unstable_v1_close(g.stream);
	g.stream = NULL;
	if(g.display)
		wl_display_flush(g.display);
	return 0;
}

int main(int argc, char **argv)
{
	// Whoever reads the lines may go first: no signal for it, the next write just fails
	signal(SIGPIPE, SIG_IGN);
	if(argc >= 2 && !strcmp(argv[1], "list"))
		return run_list();
	if(argc >= 3 && !strcmp(argv[1], "stream"))
		return run_stream(argc - 2, argv + 2);
	fprintf(stderr, "usage: %s list | stream screen [NAME] | stream window UUID | stream virtual NAME WIDTH HEIGHT SCALE\n", argv[0]);
	return 1;
}
