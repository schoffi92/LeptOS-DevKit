/*
 * myapp - a console program for LeptOS, made from the devkit's c-console
 * template. It runs in a Terminal window ("terminal": true in
 * manifest.json) and is plain C with the usual library: stdio, files,
 * getenv, sockets and the rest of POSIX.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    printf("Hello from My App!\n\n");
    for (int i = 1; i < argc; i++)
        printf("argument %d: %s\n", i, argv[i]);

    char cwd[256];
    if (getcwd(cwd, sizeof cwd))
        printf("working directory: %s\n", cwd);

    /* Run from a Terminal window: wait, so the window does not close
       before the text is read. */
    if (isatty(0)) {
        printf("\nPress Enter to close.");
        fflush(stdout);
        char line[16];
        if (!fgets(line, sizeof line, stdin))
            return 0;
    }
    return 0;
}
