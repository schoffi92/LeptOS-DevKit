/*
 * mo IN.po OUT.mo - compiles a translation where there is no msgfmt (LeptOS).
 * Fuzzy, obsolete and empty ones are left out; it checks no more than it must.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct text { char *s; size_t n; };             /* with the NULs of plurals */
static struct { struct text id, str; } all[4000];
static int count;

static void add(struct text *t, const char *q, int lineno)
{
    char *end = strrchr(q, '"');
    if (*q != '"' || end == q) {
        fprintf(stderr, "mo: line %d: no text in quotes\n", lineno);
        exit(1);
    }
    t->s = realloc(t->s, t->n + strlen(q) + 1);
    if (!t->s)
        exit(1);
    for (q++; q < end; q++) {
        char c = *q;
        if (c == '\\' && q + 1 < end) {
            c = *++q;
            c = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
        }
        t->s[t->n++] = c;
    }
    t->s[t->n] = '\0';
}

static void done(struct text *id, struct text *str, int *fuzzy)
{
    if (id->s && str->n && !*fuzzy && count < 4000) {
        all[count].id = *id;
        all[count++].str = *str;
    }
    memset(id, 0, sizeof *id);
    memset(str, 0, sizeof *str);
    *fuzzy = 0;
}

static int by_id(const void *a, const void *b)
{
    return strcmp(((const struct text *)a)->s, ((const struct text *)b)->s);
}

static void word(FILE *f, size_t v)
{
    for (int i = 0; i < 4; i++)
        putc((int)(v >> (8 * i)) & 255, f);
}

int main(int argc, char **argv)
{
    char line[8192];
    struct text id = { 0 }, str = { 0 }, *now = NULL;
    int fuzzy = 0, next_fuzzy = 0, n = 0;
    FILE *in = argc == 3 ? fopen(argv[1], "r") : NULL;
    if (!in) {
        fprintf(stderr, "usage: mo IN.po OUT.mo\n");
        return 2;
    }
    while (fgets(line, sizeof line, in)) {
        n++;
        if (!strncmp(line, "#,", 2) && strstr(line, "fuzzy"))
            next_fuzzy = 1;
        if (!strncmp(line, "msgid_plural ", 13)) {
            id.s[id.n++] = '\0';
            add(&id, line + 13, n);
        } else if (!strncmp(line, "msgid ", 6)) {
            done(&id, &str, &fuzzy);
            fuzzy = next_fuzzy;
            next_fuzzy = 0;
            add(now = &id, line + 6, n);
        } else if (!strncmp(line, "msgstr[", 7)) {
            if (line[7] != '0')
                str.s[str.n++] = '\0';
            add(now = &str, strchr(line, ' ') + 1, n);
        } else if (!strncmp(line, "msgstr ", 7)) {
            add(now = &str, line + 7, n);
        } else if (*line == '"' && now) {
            add(now, line, n);
        }
    }
    done(&id, &str, &fuzzy);
    fclose(in);
    qsort(all, (size_t)count, sizeof *all, by_id);
    FILE *f = fopen(argv[2], "wb");
    if (!f) {
        perror(argv[2]);
        return 1;
    }
    size_t at = 28 + 16 * (size_t)count;
    word(f, 0x950412de), word(f, 0), word(f, (size_t)count);
    word(f, 28), word(f, 28 + 8 * (size_t)count), word(f, 0), word(f, at);
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < count; i++) {
            size_t len = k ? all[i].str.n : all[i].id.n;
            word(f, len), word(f, at);
            at += len + 1;
        }
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < count; i++)
            fwrite(k ? all[i].str.s : all[i].id.s, 1, (k ? all[i].str.n : all[i].id.n) + 1, f);
    return fclose(f) != 0;
}
