/*
 * software-check - started with the session (/etc/session): if the user
 * wants it, it gets the sources' lists anew every day or every Monday and, if
 * there is something newer that was not told yet, shows a notification. It
 * installs nothing. When is chosen on the Software Center's Sources page:
 * ~/.config/software-check holds "daily" or "monday"; without that file, or
 * with anything else in it, it never looks.
 */
#include <fcntl.h>
#include <libintl.h>
#include <locale.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define _(s) gettext(s)
#ifdef SW_TEST
#define SCPT "./scpt"
#else
#define SCPT "/apps/software/bin/scpt"
#endif
#define DAY 86400

extern char **environ;
static char home[300];

static int run(char *const argv[], const char *out)
{
    posix_spawn_file_actions_t fa;
    pid_t pid;
    int st = 1;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, out, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    if (posix_spawnp(&pid, argv[0], &fa, NULL, argv, environ) == 0)
        waitpid(pid, &st, 0);
    posix_spawn_file_actions_destroy(&fa);
    return st;
}

/* 1 if it could look: 0 when not one source could be reached (offline, say). */
static int check(void)
{
    char now[340], told[340], got[340], line[400], old[400], title[120], body[300];
    int apps = 0, security = 0, system = 0, fresh = 0, looked;
    snprintf(now, sizeof now, "%s/.cache/software/updates", home);
    snprintf(told, sizeof told, "%s/.cache/software/told", home);
    snprintf(got, sizeof got, "%s/.cache/software/refreshed", home);
    /* It says a line for each list it got. Without any, those of before still
       count. */
    looked = run((char *const[]){ SCPT, "--plain", "refresh", NULL }, got) == 0;
    FILE *g = fopen(got, "r");
    looked |= g && fgetc(g) != EOF;
    if (g)
        fclose(g);
    unlink(got);
    if (run((char *const[]){ SCPT, "--plain", "updates", NULL }, now) != 0)
        return looked;
    FILE *f = fopen(now, "r"), *t = NULL;
    while (f && fgets(line, sizeof line, f)) {
        int known = 0;
        if ((t = fopen(told, "r"))) {
            while (fgets(old, sizeof old, t))
                known |= !strcmp(old, line);
            fclose(t);
        }
        fresh |= !known;
        if (!strncmp(line, "system\t", 7)) {
            system++;
            security |= !known && strstr(line, "\tsecurity\n") != NULL;
        } else {
            apps++;
        }
    }
    if (f)
        fclose(f);
    if (!fresh)
        return looked;
    if (security)
        snprintf(title, sizeof title, "%s", _("A security update for LeptOS"));
    else
        snprintf(title, sizeof title, "%s", system ? _("An update for LeptOS") : _("Updates for your apps"));
    snprintf(body, sizeof body, _("Updates of LeptOS: %d, of apps: %d.\nOpen the Software Center to install them."), system,
             apps);
    /* Told only once: remembered when it was really shown. */
    if (run((char *const[]){ "notify", "-a", "Software Center", "-t", security ? "20000" : "8000", "-w", "30", title, body,
                             NULL }, "/dev/null") == 0)
        rename(now, told);
    return looked;
}

/* Is it time to look? last: when it did, 0 for never. A time that lies ahead
   (the clock was wrong) does not count. */
static int due(const char *when, time_t now, time_t last)
{
    if (last > now)
        last = 0;
    if (!strcmp(when, "daily"))
        return now - last >= DAY;
    if (strcmp(when, "monday"))
        return 0;
    struct tm t = *localtime(&now);     /* back to Monday, 0:00: a computer that was */
    t.tm_mday -= (t.tm_wday + 6) % 7;   /* off then looks when it is on again */
    t.tm_hour = t.tm_min = t.tm_sec = 0;
    t.tm_isdst = -1;
    return last < mktime(&t);
}

static void chosen(const char *file, char when[16])
{
    FILE *f = fopen(file, "r");
    when[0] = '\0';
    if (f) {
        if (!fgets(when, 16, f))
            when[0] = '\0';
        fclose(f);
    }
    when[strcspn(when, "\n")] = '\0';
}

int main(int argc, char **argv)
{
    char stamp[340], file[340], when[16];
    struct stat st;
    (void)argc, (void)argv;
#ifdef SW_TEST                          /* software-check FILE NOW LAST: due? */
    if (argc == 4) {
        chosen(argv[1], when);
        puts(due(when, atoll(argv[2]), atoll(argv[3])) ? "yes" : "no");
        return 0;
    }
    if (argc == 2 && getenv("HOME")) {  /* software-check look: now */
        snprintf(home, sizeof home, "%s", getenv("HOME"));
        puts(check() ? "looked" : "offline");
        return 0;
    }
#endif
    const char *h = getenv("HOME");
    setlocale(LC_ALL, "");
    bindtextdomain("software", "/apps/software/locale");
    textdomain("software");
    if (!h || *h != '/' || access(SCPT, X_OK) != 0)
        return 0;
    snprintf(home, sizeof home, "%s", h);
    snprintf(file, sizeof file, "%s/.config/software-check", home);
    snprintf(stamp, sizeof stamp, "%s/.cache/software/checked", home);
    sleep(60);                          /* the network, and the user, first */
    for (;; sleep(1800)) {
        chosen(file, when);
        if (!due(when, time(NULL), stat(stamp, &st) == 0 ? st.st_mtime : 0))
            continue;
        if (!check())
            continue;                   /* again in half an hour */
        FILE *f = fopen(stamp, "w");
        if (f)
            fclose(f);
    }
}
