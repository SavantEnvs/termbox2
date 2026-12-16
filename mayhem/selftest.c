/* Known-answer functional checks of termbox2's public API, run by test.sh after upstream's own
 * suite (tests/run.sh). Built with normal flags by build.sh. Prints one "ok"/"not ok" line per check and a final
 * "SUMMARY passed=<p> failed=<f>" line. */
#define _GNU_SOURCE
#define TB_IMPL
#define TB_OPT_ATTR_W 64
#define TB_OPT_EGC
#include "termbox2.h"
#include <pty.h>
#include <stdio.h>
#include <stdlib.h>

static int passed, failed;
#define CHECK(name, cond) do { if (cond) { passed++; printf("ok - %s\n", name); } \
    else { failed++; printf("not ok - %s\n", name); } } while (0)

static void env(void) {
    unsetenv("HOME"); unsetenv("TERMINFO_DIRS");
    setenv("TERM", "xterm", 1); setenv("TERMINFO", "/nonexistent", 1);
}

static void test_utf8(void) {
    uint32_t cp = 0;
    CHECK("utf8 decode 2-byte", tb_utf8_char_to_unicode(&cp, "\xc3\xa9") == 2 && cp == 0xe9);
    CHECK("utf8 decode 3-byte", tb_utf8_char_to_unicode(&cp, "\xe2\x82\xac") == 3 && cp == 0x20ac);
    CHECK("utf8 decode 4-byte", tb_utf8_char_to_unicode(&cp, "\xf0\x9f\x98\x80") == 4 && cp == 0x1f600);
    CHECK("utf8 char length", tb_utf8_char_length('\xe2') == 3 && tb_utf8_char_length('a') == 1);
    char out[8] = {0};
    int l = tb_utf8_unicode_to_char(out, 0x20ac);
    CHECK("utf8 encode euro", l == 3 && memcmp(out, "\xe2\x82\xac", 3) == 0);
    CHECK("wcwidth ascii", tb_wcwidth('A') == 1);
    CHECK("wcwidth CJK", tb_wcwidth(0x4e00) == 2);
    CHECK("wcwidth combining", tb_wcwidth(0x0301) == 0);
}

/* Feed bytes as terminal input and collect up to `max` events. */
static int feed(const char *bytes, size_t n, int mode, struct tb_event *evs, int max) {
    int p[2], o[2], cnt = 0;
    if (pipe(p) || pipe(o)) return -1;
    int wfd = o[1]; /* termbox's own output (a few hundred bytes of init sequences) */
    env();
    if (tb_init_rwfd(p[0], wfd) != TB_OK) return -1;
    tb_set_input_mode(mode);
    (void)!write(p[1], bytes, n);
    close(p[1]);
    for (int i = 0; i < 64 && cnt < max; i++) {
        struct tb_event ev;
        memset(&ev, 0, sizeof ev);
        if (tb_peek_event(&ev, 0) == TB_OK) evs[cnt++] = ev;
    }
    tb_shutdown();
    close(p[0]); close(o[0]); close(o[1]);
    return cnt;
}

static void test_input(void) {
    struct tb_event e[8];
    int n = feed("a\xc3\xa9\x1bOA", 6, TB_INPUT_ESC, e, 8);
    CHECK("input: 3 events from 'a', U+00E9, arrow-up", n == 3);
    CHECK("input: char 'a'", n >= 1 && e[0].type == TB_EVENT_KEY && e[0].ch == 'a');
    CHECK("input: utf-8 char", n >= 2 && e[1].type == TB_EVENT_KEY && e[1].ch == 0xe9);
    CHECK("input: arrow up cap", n >= 3 && e[2].type == TB_EVENT_KEY && e[2].key == TB_KEY_ARROW_UP);

    n = feed("\x1b[1;5C", 6, TB_INPUT_ESC, e, 8);
    CHECK("input: ctrl+right", n == 1 && e[0].key == TB_KEY_ARROW_RIGHT && (e[0].mod & TB_MOD_CTRL));

    n = feed("\x1b[<0;5;7M\x1b[<0;5;7m", 18, TB_INPUT_ESC | TB_INPUT_MOUSE, e, 8);
    CHECK("mouse 1006 press", n == 2 && e[0].type == TB_EVENT_MOUSE && e[0].key == TB_KEY_MOUSE_LEFT &&
          e[0].x == 4 && e[0].y == 6);
    CHECK("mouse 1006 release", n == 2 && e[1].key == TB_KEY_MOUSE_RELEASE);

    n = feed("\x1b[32;300;400M", 13, TB_INPUT_ESC | TB_INPUT_MOUSE, e, 8);
    CHECK("mouse 1015 large coords", n == 1 && e[0].type == TB_EVENT_MOUSE &&
          e[0].key == TB_KEY_MOUSE_LEFT && e[0].x == 299 && e[0].y == 399);

    n = feed("\x1b[M\x22\x2a\x30", 6, TB_INPUT_ESC | TB_INPUT_MOUSE, e, 8);
    CHECK("mouse vt200 right", n == 1 && e[0].key == TB_KEY_MOUSE_RIGHT && e[0].x == 9 && e[0].y == 15);

    n = feed("\x1b" "x", 2, TB_INPUT_ALT, e, 8);
    CHECK("alt mode: alt+x", n == 1 && e[0].ch == 'x' && (e[0].mod & TB_MOD_ALT));
}

static void test_render(void) {
    int m, s, p[2];
    struct winsize ws = {24, 80, 0, 0};
    if (openpty(&m, &s, NULL, NULL, &ws) != 0 || pipe(p) != 0) {
        CHECK("render: openpty", 0);
        return;
    }
    fcntl(p[0], F_SETFL, O_NONBLOCK);
    env();
    CHECK("render: init", tb_init_rwfd(s, p[1]) == TB_OK);
    CHECK("render: size 80x24", tb_width() == 80 && tb_height() == 24);
    size_t w = 0;
    tb_print_ex(2, 3, TB_RED, TB_DEFAULT, &w, "h\xc3\xa9\xe4\xb8\x80z");
    CHECK("render: printed width", w == 5);
    struct tb_cell *c = NULL;
    CHECK("render: cell 'h'", tb_get_cell(2, 3, 1, &c) == TB_OK && c->ch == 'h' && c->fg == TB_RED);
    CHECK("render: cell U+00E9", tb_get_cell(3, 3, 1, &c) == TB_OK && c->ch == 0xe9);
    CHECK("render: wide cell", tb_get_cell(4, 3, 1, &c) == TB_OK && c->ch == 0x4e00);
    CHECK("render: after wide", tb_get_cell(6, 3, 1, &c) == TB_OK && c->ch == 'z');
    uint32_t egc[2] = {'e', 0x301};
    tb_set_cell_ex(0, 0, egc, 2, TB_DEFAULT, TB_DEFAULT);
    CHECK("render: egc cell", tb_get_cell(0, 0, 1, &c) == TB_OK && c->ch == 'e' && c->nech == 2 &&
          c->ech[1] == 0x301);
    CHECK("render: out of bounds rejected", tb_set_cell(80, 0, 'x', 0, 0) == TB_ERR_OUT_OF_BOUNDS);
    tb_print(10, 10, TB_DEFAULT, TB_DEFAULT, "MARKER");
    tb_present();
    char buf[65536];
    ssize_t got = read(p[0], buf, sizeof buf - 1);
    if (got < 0) got = 0;
    buf[got] = 0;
    CHECK("render: present wrote text", memmem(buf, got, "MARKER", 6) != NULL);
    CHECK("render: present wrote utf-8", memmem(buf, got, "h\xc3\xa9\xe4\xb8\x80z", 7) != NULL ||
          (memmem(buf, got, "\xc3\xa9", 2) && memmem(buf, got, "\xe4\xb8\x80", 3)));
    CHECK("render: present cursor move", memmem(buf, got, "\x1b[11;11H", 8) != NULL);
    tb_shutdown();
    close(m); close(s); close(p[0]); close(p[1]);
}

int main(void) {
    test_utf8();
    test_input();
    test_render();
    printf("SUMMARY passed=%d failed=%d\n", passed, failed);
    return failed ? 1 : 0;
}
