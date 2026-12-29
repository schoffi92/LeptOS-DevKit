/* SPDX-License-Identifier: GPL-2.0-only
 * dialogs.c - stands in for LeptOS's /bin/filedlg, msgbox and inputbox,
 * which the simulator has not: writes what it was asked to /tmp/asked and
 * answers with the next line of /tmp/answers. "-": cancelled, or No. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    static char line[700], rest[4000];
    size_t n = 0;
    FILE *f = fopen("/tmp/asked", "a");
    if (f) {
        for (int i = 0; i < argc; i++) {
            for (char *c = argv[i]; *c; c++) if (*c == '\n') *c = '/';
            fprintf(f, "%s%s", i ? "|" : "", argv[i]);
        }
        fputc('\n', f);
        fclose(f);
    }
    if ((f = fopen("/tmp/answers", "r"))) {
        if (fgets(line, sizeof line, f)) n = fread(rest, 1, sizeof rest, f);
        fclose(f);
        if ((f = fopen("/tmp/answers", "w"))) { fwrite(rest, 1, n, f); fclose(f); }
    }
    line[strcspn(line, "\n")] = 0;
    if (!strcmp(line, "-")) return 1;
    if (strstr(argv[0], "msgbox")) return 0;
    if (!*line || argc < 4 || !(f = fopen(argv[strstr(argv[0], "filedlg") ? 3 : argc - 1], "w"))) return 1;
    fputs(line, f);
    fclose(f);
    return 0;
}
