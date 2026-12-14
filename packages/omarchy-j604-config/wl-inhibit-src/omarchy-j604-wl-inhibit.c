/* SPDX-License-Identifier: MIT */
/*
 * omarchy-j604-wl-inhibit: Wayland idle-inhibit-unstable-v1 helper.
 *
 * Binds wl_compositor and zwp_idle_inhibit_manager_v1 on a bare unmapped
 * wl_surface (zero buffer, no shell surface) and toggles a compositor idle
 * inhibitor in response to line-oriented stdin commands:
 *   "1\n" -> acquire inhibitor (idempotent), reply "OK 1\n"
 *   "0\n" -> release inhibitor (idempotent), reply "OK 0\n"
 *
 * Exits 0 on stdin EOF, SIGTERM, or SIGINT; exits non-zero on Wayland
 * connection or protocol failure so the parent daemon can reconnect.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-client.h>

#include "idle-inhibit-unstable-v1-client-protocol.h"

struct app_state {
	struct wl_display *display;
	struct wl_registry *registry;
	struct wl_compositor *compositor;
	struct zwp_idle_inhibit_manager_v1 *inhibit_manager;
	struct wl_surface *surface;
	struct zwp_idle_inhibitor_v1 *inhibitor;
};

static volatile sig_atomic_t g_stop = 0;

static void handle_signal(int sig)
{
	(void)sig;
	g_stop = 1;
}

static void registry_global(void *data, struct wl_registry *registry,
			    uint32_t name, const char *interface,
			    uint32_t version)
{
	struct app_state *state = data;

	(void)version;
	if (strcmp(interface, wl_compositor_interface.name) == 0 &&
	    !state->compositor) {
		state->compositor = wl_registry_bind(
			registry, name, &wl_compositor_interface, 1);
	} else if (strcmp(interface,
			  zwp_idle_inhibit_manager_v1_interface.name) == 0 &&
		   !state->inhibit_manager) {
		state->inhibit_manager = wl_registry_bind(
			registry, name, &zwp_idle_inhibit_manager_v1_interface,
			1);
	}
}

static void registry_global_remove(void *data, struct wl_registry *registry,
				   uint32_t name)
{
	(void)data;
	(void)registry;
	(void)name;
}

static const struct wl_registry_listener registry_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static int flush_wayland(struct wl_display *display)
{
	int wl_fd = wl_display_get_fd(display);

	while (wl_display_flush(display) < 0) {
		if (errno != EAGAIN)
			return -1;
		if (g_stop)
			return 0;

		struct pollfd pfd = {
			.fd = wl_fd,
			.events = POLLOUT,
		};
		int ret = poll(&pfd, 1, 1000);
		if (ret < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))
			return -1;
	}

	return wl_display_get_error(display) == 0 ? 0 : -1;
}

static int handle_command(struct app_state *state, char *line)
{
	size_t len = strlen(line);

	while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' ||
			   line[len - 1] == ' ' || line[len - 1] == '\t')) {
		line[--len] = '\0';
	}

	char *cmd = line;
	while (*cmd == ' ' || *cmd == '\t')
		cmd++;

	if (*cmd == '\0')
		return 0;

	if (strcmp(cmd, "1") == 0) {
		if (!state->inhibitor) {
			state->inhibitor =
				zwp_idle_inhibit_manager_v1_create_inhibitor(
					state->inhibit_manager, state->surface);
			if (!state->inhibitor)
				return -1;
		}
		if (flush_wayland(state->display) < 0)
			return -1;
		fputs("OK 1\n", stdout);
		fflush(stdout);
		return 0;
	}

	if (strcmp(cmd, "0") == 0) {
		if (state->inhibitor) {
			zwp_idle_inhibitor_v1_destroy(state->inhibitor);
			state->inhibitor = NULL;
		}
		if (flush_wayland(state->display) < 0)
			return -1;
		fputs("OK 0\n", stdout);
		fflush(stdout);
		return 0;
	}

	fputs("ERR\n", stdout);
	fflush(stdout);
	return 0;
}

static void cleanup(struct app_state *state, bool flush_before_disconnect)
{
	if (state->inhibitor) {
		zwp_idle_inhibitor_v1_destroy(state->inhibitor);
		state->inhibitor = NULL;
	}
	if (state->surface) {
		wl_surface_destroy(state->surface);
		state->surface = NULL;
	}
	if (state->inhibit_manager) {
		zwp_idle_inhibit_manager_v1_destroy(state->inhibit_manager);
		state->inhibit_manager = NULL;
	}
	if (state->compositor) {
		wl_compositor_destroy(state->compositor);
		state->compositor = NULL;
	}
	if (state->registry) {
		wl_registry_destroy(state->registry);
		state->registry = NULL;
	}
	if (state->display) {
		if (flush_before_disconnect)
			wl_display_flush(state->display);
		wl_display_disconnect(state->display);
		state->display = NULL;
	}
}

int main(void)
{
	struct app_state state;
	memset(&state, 0, sizeof(state));

	signal(SIGPIPE, SIG_IGN);

	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handle_signal;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	if (sigaction(SIGTERM, &sa, NULL) < 0 ||
	    sigaction(SIGINT, &sa, NULL) < 0) {
		return 1;
	}

	state.display = wl_display_connect(NULL);
	if (!state.display)
		return 1;

	state.registry = wl_display_get_registry(state.display);
	if (!state.registry) {
		cleanup(&state, false);
		return 1;
	}

	wl_registry_add_listener(state.registry, &registry_listener, &state);
	if (wl_display_roundtrip(state.display) < 0 ||
	    !state.compositor || !state.inhibit_manager) {
		cleanup(&state, false);
		return 1;
	}

	state.surface = wl_compositor_create_surface(state.compositor);
	if (!state.surface || wl_display_roundtrip(state.display) < 0) {
		cleanup(&state, false);
		return 1;
	}

	int wl_fd = wl_display_get_fd(state.display);
	char line_buf[256];
	size_t line_len = 0;
	bool discard_line = false;
	int err = 0;

	while (!g_stop) {
		while (wl_display_prepare_read(state.display) != 0) {
			if (wl_display_dispatch_pending(state.display) < 0) {
				err = 1;
				break;
			}
		}
		if (err)
			break;

		short wl_events = POLLIN;
		if (wl_display_flush(state.display) < 0) {
			if (errno == EAGAIN) {
				wl_events |= POLLOUT;
			} else {
				wl_display_cancel_read(state.display);
				err = 1;
				break;
			}
		}

		struct pollfd fds[2] = {
			{ .fd = wl_fd, .events = wl_events, .revents = 0 },
			{ .fd = STDIN_FILENO, .events = POLLIN, .revents = 0 },
		};

		int ret = poll(fds, 2, -1);
		if (ret < 0) {
			wl_display_cancel_read(state.display);
			if (errno == EINTR)
				continue;
			err = 1;
			break;
		}

		if (fds[0].revents & (POLLIN | POLLERR | POLLHUP)) {
			if (wl_display_read_events(state.display) < 0 ||
			    wl_display_dispatch_pending(state.display) < 0) {
				err = 1;
				break;
			}
			if ((fds[0].revents & (POLLERR | POLLHUP)) &&
			    wl_display_get_error(state.display) != 0) {
				err = 1;
				break;
			}
		} else {
			wl_display_cancel_read(state.display);
		}

		if (fds[0].revents & POLLNVAL) {
			err = 1;
			break;
		}

		if (fds[0].revents & POLLOUT) {
			if (wl_display_flush(state.display) < 0 &&
			    errno != EAGAIN) {
				err = 1;
				break;
			}
		}

		if (fds[1].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) {
			char chunk[256];
			ssize_t n = read(STDIN_FILENO, chunk, sizeof(chunk));
			if (n == 0) {
				if (line_len > 0 && !discard_line) {
					line_buf[line_len] = '\0';
					if (handle_command(&state, line_buf) < 0)
						err = 1;
				}
				break;
			}
			if (n < 0) {
				if (errno == EINTR || errno == EAGAIN)
					continue;
				break;
			}

			for (ssize_t i = 0; i < n; i++) {
				char c = chunk[i];
				if (c == '\n') {
					if (discard_line) {
						discard_line = false;
						line_len = 0;
						fputs("ERR\n", stdout);
						fflush(stdout);
					} else {
						line_buf[line_len] = '\0';
						line_len = 0;
						if (handle_command(&state,
								   line_buf) < 0) {
							err = 1;
							break;
						}
					}
				} else if (!discard_line) {
					if (line_len + 1 < sizeof(line_buf)) {
						line_buf[line_len++] = c;
					} else {
						discard_line = true;
						line_len = 0;
					}
				}
			}
			if (err)
				break;
		}

		if (wl_display_get_error(state.display) != 0) {
			err = 1;
			break;
		}
	}

	cleanup(&state, err == 0);
	return err ? 1 : 0;
}
