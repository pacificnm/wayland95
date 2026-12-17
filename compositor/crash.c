// When the compositor crashes: where it was (a backtrace) and what the
// programs had just asked of it (the last Wayland requests), written to
// stderr, which is the session log; wayland95-session puts the end of that
// log into the problem report. Without this a report says only "SIGSEGV".
//
// The handler may only use async-signal-safe calls (write, no malloc, no
// stdio): everything it prints is prepared beforehand. backtrace() and
// dladdr() aren't on that list, but are safe in practice once backtrace()
// has been called once (it loads libgcc_s then); the Qt programs' crash
// handler (apps/common/crashhandler.cpp) does the same.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-server-core.h>

#include "server.h"

// ---------------------------------------- the last requests, in a ring

#define RING_SIZE 32
#define LINE_SIZE 160

static char ring[RING_SIZE][LINE_SIZE];
static unsigned ring_next;

static void protocol_logger(void *data, enum wl_protocol_logger_type type,
		const struct wl_protocol_logger_message *message)
{
	if (type != WL_PROTOCOL_LOGGER_REQUEST)
		return; // (only what clients ask: events are far more, and ours)
	struct wl_client *client = wl_resource_get_client(message->resource);
	pid_t pid = 0;
	wl_client_get_credentials(client, &pid, NULL, NULL);
	char *line = ring[ring_next % RING_SIZE];
	// (the line is cleared first, so the handler never sees half of one)
	line[0] = '\0';
	snprintf(line, LINE_SIZE, "pid %d: %s@%u.%s", (int)pid, wl_resource_get_class(message->resource),
			wl_resource_get_id(message->resource), message->message->name);
	ring_next++;
}

// ------------------------------------------------------------- the handler

static void put(const char *s)
{
	if (!s)
		return;
	size_t n = strlen(s);
	while (n > 0) {
		ssize_t w = write(STDERR_FILENO, s, n);
		if (w <= 0)
			return;
		s += w;
		n -= (size_t)w;
	}
}

static void put_number(unsigned long long n, int base)
{
	char buf[32];
	int i = sizeof buf;
	buf[--i] = '\0';
	do {
		int d = (int)(n % base);
		buf[--i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
		n /= base;
	} while (n && i > 0);
	put(buf + i);
}

static const char *signal_name(int sig)
{
	switch (sig) {
	case SIGSEGV: return "SIGSEGV (invalid memory access)";
	case SIGABRT: return "SIGABRT (aborted)";
	case SIGBUS: return "SIGBUS (bus error)";
	case SIGFPE: return "SIGFPE (arithmetic error)";
	case SIGILL: return "SIGILL (illegal instruction)";
	default: return "signal";
	}
}

static const int crash_signals[] = { SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL };

static void on_crash(int sig, siginfo_t *info, void *context)
{
	put("\n== wayland95-compositor crashed: ");
	put(signal_name(sig));
	// (si_code > 0: from the kernel, a real fault, not kill)
	if (info && info->si_code > 0 && (sig == SIGSEGV || sig == SIGBUS)) {
		put(" at address 0x");
		put_number((unsigned long long)(uintptr_t)info->si_addr, 16);
	}
	put("\n== Backtrace\n");
	void *frames[64];
	int n = backtrace(frames, 64);
	backtrace_symbols_fd(frames, n, STDERR_FILENO);
	// module + offset: `addr2line -f -C -e MODULE OFFSET`, with the debug
	// symbols installed (wayland95-dbgsym, libwlroots-0.18-dbgsym), gives
	// the source line
	put("== Frames (module+offset)\n");
	for (int i = 0; i < n; i++) {
		Dl_info dl;
		put("#");
		put_number((unsigned long long)i, 10);
		put(" ");
		if (dladdr(frames[i], &dl) && dl.dli_fname) {
			put(dl.dli_fname);
			put("+0x");
			put_number((unsigned long long)((uintptr_t)frames[i] - (uintptr_t)dl.dli_fbase), 16);
			if (dl.dli_sname) {
				put(" (");
				put(dl.dli_sname);
				put(")");
			}
		} else {
			put("0x");
			put_number((unsigned long long)(uintptr_t)frames[i], 16);
		}
		put("\n");
	}
	put("== Last Wayland requests (oldest first)\n");
	unsigned next = ring_next;
	for (unsigned i = 0; i < RING_SIZE; i++) {
		const char *line = ring[(next + i) % RING_SIZE];
		if (line[0]) {
			put(line);
			put("\n");
		}
	}
	put("== end of crash report\n");
	// the default action now (SA_RESETHAND put it back): the real signal, so
	// the session sees the crash (status 139) and a core dump is written
	raise(sig);
}

void crash_init(struct server *server)
{
	// (loads libgcc_s now, not inside the handler)
	void *warm[1];
	backtrace(warm, 1);

	// its own stack: a stack overflow is reported too
	static char alt_stack[64 * 1024];
	stack_t ss = { .ss_sp = alt_stack, .ss_size = sizeof alt_stack, .ss_flags = 0 };
	sigaltstack(&ss, NULL);

	struct sigaction sa;
	memset(&sa, 0, sizeof sa);
	sa.sa_sigaction = on_crash;
	sa.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK;
	sigemptyset(&sa.sa_mask);
	for (size_t i = 0; i < sizeof crash_signals / sizeof crash_signals[0]; i++)
		sigaction(crash_signals[i], &sa, NULL);

	wl_display_add_protocol_logger(server->display, protocol_logger, NULL);
}
