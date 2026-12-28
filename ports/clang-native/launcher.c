/* launcher.c - clang, clang++, ld.lld, llvm-ar and the others in the pack's
 * bin: LLVM's tools are one program there, bin/llvm, which goes by the name it
 * is started with (a pack holds no links). This starts it: with its own full
 * name, by which LLVM also finds its folders. */
#include <errno.h>
#include <limits.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define HOME_DIR "/apps/clang/bin"

extern char **environ;

/* The folder of the program NAME was started from. */
static int folder(const char *name, char *dir, size_t size)
{
    const char *slash = strrchr(name, '/'), *path = getenv("PATH");
    char file[PATH_MAX];

    if (slash)
        return snprintf(dir, size, "%.*s", slash == name ? 1 : (int)(slash - name), name) < (int)size;
    while (path && *path) {
        size_t n = strcspn(path, ":");
        if (snprintf(file, sizeof file, "%.*s/%s", (int)n, path, name) < (int)sizeof file
                && access(file, X_OK) == 0 && n > 0
                && snprintf(file, sizeof file, "%.*s/llvm", (int)n, path) < (int)sizeof file
                && access(file, X_OK) == 0)
            return snprintf(dir, size, "%.*s", (int)n, path) < (int)size;
        path += n + (path[n] == ':');
    }
    return snprintf(dir, size, "%s", HOME_DIR) < (int)size;
}

int main(int argc, char **argv)
{
    char dir[PATH_MAX - 64], self[PATH_MAX], llvm[PATH_MAX];
    const char *base;
    pid_t child;
    int status;

    if (argc < 1)
        return 1;
    base = strrchr(argv[0], '/');
    base = base ? base + 1 : argv[0];
    if (!folder(argv[0], dir, sizeof dir)
            || snprintf(self, sizeof self, "%s/%s", dir, base) >= (int)sizeof self)
        return fprintf(stderr, "%s: the name is too long\n", base), 1;
    snprintf(llvm, sizeof llvm, "%s/llvm", dir);
    argv[0] = self;
    execv(llvm, argv);
    if (errno == ENOSYS || errno == EPERM) {     /* the devkit's simulator */
        if ((errno = posix_spawn(&child, llvm, NULL, NULL, argv, environ)) == 0) {
            while (waitpid(child, &status, 0) < 0)
                if (errno != EINTR)
                    return 1;
            return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        }
    }
    fprintf(stderr, "%s: %s: %s\n", base, llvm, strerror(errno));
    return 1;
}
