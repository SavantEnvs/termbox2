/* Compiled terminfo file: tb_init loads $TERMINFO/<c>/<TERM> and parses it (header, names,
 * booleans, numbers, string offsets/table, extended format), builds the key cap trie from it, and
 * then emits the parsed caps when drawing. The input is the terminfo file. */
#include "tb_fuzz_common.h"

static char tbf_dir[512];

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    char path[600];
    if (!tbf_dir[0]) {
        const char *t = getenv("TMPDIR");
        snprintf(tbf_dir, sizeof tbf_dir, "%s/tbtiXXXXXX", t && *t ? t : "/tmp");
        if (!mkdtemp(tbf_dir)) { tbf_dir[0] = 0; return 0; }
        snprintf(path, sizeof path, "%s/f", tbf_dir);
        mkdir(path, 0700);
    }
    snprintf(path, sizeof path, "%s/f/fuzzterm", tbf_dir);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fwrite(d, 1, n, f);
    fclose(f);
    tbf_env("fuzzterm", tbf_dir);

    int rfd, own_pipe[2] = {-1, -1};
    if (tbf_pty() == 0) {
        rfd = tbf_slave;
    } else { /* no pty available: still parse the terminfo, through a pipe */
        if (pipe(own_pipe)) return 0;
        rfd = own_pipe[0];
        if (tbf_null < 0) tbf_null = open("/dev/null", O_WRONLY);
    }
    if (tb_init_rwfd(rfd, tbf_null) == TB_OK) {
        tb_set_input_mode(TB_INPUT_ESC | TB_INPUT_MOUSE);
        tb_print(0, 0, TB_RED | TB_BOLD | TB_UNDERLINE, TB_BLUE, "hello");
        tb_set_cursor(1, 1);
        tb_present();
        tb_hide_cursor();
        tb_clear();
        tb_present();
        static const char keys[] = "\x1b[A\x1bOPx\x1b[1;5C\x1b[<0;5;5M\x1b[3~";
        int wfd = own_pipe[1] >= 0 ? own_pipe[1] : tbf_master;
        (void)!write(wfd, keys, sizeof keys - 1);
        struct tb_event ev;
        for (int i = 0; i < 16; i++) tb_peek_event(&ev, 0);
        tb_shutdown();
    }
    tbf_drain();
    if (own_pipe[0] >= 0) { close(own_pipe[0]); close(own_pipe[1]); }
    return 0;
}
