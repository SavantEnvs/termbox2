/* Shared setup for the termbox2 fuzz harnesses. termbox2 is a single-header library: the
 * implementation is compiled into the harness TU (TB_IMPL), with the same options upstream's
 * Makefile uses for libtermbox2 (TB_LIB_OPTS = 64-bit attrs + extended grapheme clusters). */
#define _GNU_SOURCE
#define TB_IMPL
#define TB_OPT_ATTR_W 64
#define TB_OPT_EGC
#include "termbox2.h"
#include <pty.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Deterministic terminfo lookup: no per-user dirs, only $TERMINFO and the image's system dirs. */
static void tbf_env(const char *term, const char *terminfo) {
    unsetenv("HOME");
    unsetenv("TERMINFO_DIRS");
    setenv("TERM", term, 1);
    setenv("TERMINFO", terminfo, 1);
}

/* A pty gives termbox a real screen size (no tty => width/height stay -1). The master is
 * non-blocking so the harness can drain whatever termbox wrote. Kept across inputs; its window
 * size is reset at the start of every input. */
static int tbf_master = -1, tbf_slave = -1, tbf_null = -1;
static int tbf_pty(void) {
    if (tbf_null < 0) tbf_null = open("/dev/null", O_WRONLY);
    if (tbf_master < 0) {
        struct winsize ws = {24, 80, 0, 0};
        if (openpty(&tbf_master, &tbf_slave, NULL, NULL, &ws) != 0) return -1;
        fcntl(tbf_master, F_SETFL, fcntl(tbf_master, F_GETFL) | O_NONBLOCK);
    }
    struct winsize ws = {24, 80, 0, 0};
    ioctl(tbf_master, TIOCSWINSZ, &ws);
    return 0;
}
static void tbf_drain(void) {
    char b[4096];
    if (tbf_master >= 0)
        while (read(tbf_master, b, sizeof b) > 0) {}
}
