/* Drawing API with application-supplied text: tb_print (UTF-8 decode, wcwidth), tb_set_cell_ex /
 * tb_extend_cell (grapheme-cluster cell buffers), output modes, resize and tb_present diffing.
 * The input is a sequence of 4-byte ops (op, x, y, a) with optional payload. */
#include "tb_fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    tbf_env("xterm", "/nonexistent");
    if (tbf_pty()) return 0;
    /* write to /dev/null: a large frame written to the pty slave would block once its buffer fills */
    if (tb_init_rwfd(tbf_slave, tbf_null) != TB_OK) return 0;
    struct winsize ws = {24, 80, 0, 0};
    size_t i = 0;
    char s[256];
    struct tb_event ev;
    while (i + 4 <= n) {
        uint8_t op = d[i], x = d[i + 1], y = d[i + 2], a = d[i + 3];
        i += 4;
        uintattr_t fg = (uintattr_t)a << 8 | a, bg = (uintattr_t)x << 24 | y;
        size_t l = a;
        if (l > n - i) l = n - i;
        switch (op % 10) {
        case 0: memcpy(s, d + i, l); s[l] = 0; i += l; tb_print(x, y, fg, bg, s); break;
        case 1: {
            uint32_t ch[8];
            size_t k = l / 4;
            if (k > 8) k = 8;
            memcpy(ch, d + i, k * 4);
            i += k * 4;
            tb_set_cell_ex(x, y, ch, k, fg, bg);
            break;
        }
        case 2: {
            uint32_t c = 0;
            size_t k = l < 4 ? l : 4;
            memcpy(&c, d + i, k);
            i += k;
            tb_extend_cell(x, y, c);
            break;
        }
        case 3: tb_set_output_mode(1 + a % 6); break;
        case 4: tb_present(); break;
        case 5: tb_set_clear_attrs(fg, bg); tb_clear(); break;
        case 6: tb_set_cursor(x, y); break;
        case 7:
            ws.ws_col = x; ws.ws_row = y;
            ioctl(tbf_master, TIOCSWINSZ, &ws);
            raise(SIGWINCH);
            tb_peek_event(&ev, 0);
            break;
        case 8: tb_invalidate(); break;
        case 9: { uint32_t c = 0; size_t k = l < 4 ? l : 4; memcpy(&c, d + i, k); i += k; tb_set_cell(x, y, c, fg, bg); break; }
        }
    }
    tb_present();
    tb_shutdown();
    tbf_drain();
    return 0;
}
