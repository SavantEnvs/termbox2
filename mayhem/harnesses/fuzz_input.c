/* Terminal input stream: bytes the terminal sends on the tty fd, parsed by tb_peek_event
 * (escape-sequence cap trie, VT200/1006/1015 mouse reports, UTF-8 decode).
 * Byte 0 selects the input mode; the rest is what the terminal "typed". */
#include "tb_fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    static const int modes[] = {TB_INPUT_ESC, TB_INPUT_ALT, TB_INPUT_ESC | TB_INPUT_MOUSE,
                                TB_INPUT_ALT | TB_INPUT_MOUSE};
    if (n < 1) return -1;
    /* the whole input goes into one pipe write before any read; keep it under the 64 KiB pipe size */
    if (n > 60000) return -1;
    tbf_env("xterm", "/nonexistent");
    int p[2];
    if (pipe(p)) return 0;
    int wfd = open("/dev/null", O_WRONLY);
    if (tb_init_rwfd(p[0], wfd) != TB_OK) {
        close(p[0]); close(p[1]); close(wfd);
        return 0;
    }
    tb_set_input_mode(modes[d[0] & 3]);
    if (n > 1) (void)!write(p[1], d + 1, n - 1);
    close(p[1]);
    /* tb_peek_event(0) consumes at most 64 bytes of new input per call; stop once it has failed a
     * few times in a row (EOF with nothing parseable left). */
    struct tb_event ev;
    int fails = 0;
    for (size_t i = 0; i < 4 * n + 64 && fails < 3; i++) {
        if (tb_peek_event(&ev, 0) == TB_OK) fails = 0;
        else fails++;
    }
    tb_shutdown();
    close(p[0]);
    close(wfd);
    return 0;
}
