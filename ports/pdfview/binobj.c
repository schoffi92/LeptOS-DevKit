/*
 * binobj - a file as an object to link with, as "ld -r -b binary" makes it.
 *
 *   binobj OUT.o FILE
 *
 * Its bytes are at _binary_<FILE>_start, up to _binary_<FILE>_end, where every
 * character of the name FILE that C does not allow is a "_". For
 * build-leptos.sh: LeptOS's own tools have no such ld.
 */
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char names[] = "\0.rodata\0.symtab\0.strtab\0.shstrtab\0.note.GNU-stack";
enum { RODATA = 1, SYMTAB = 9, STRTAB = 17, SHSTRTAB = 25, STACK = 35 };   /* where in names */

static int fail(const char *what)
{
    fprintf(stderr, "binobj: ");
    perror(what);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: binobj OUT.o FILE\n");
        return 2;
    }
    FILE *f = fopen(argv[2], "rb");
    if (!f || fseek(f, 0, SEEK_END) != 0)
        return fail(argv[2]);
    long n = ftell(f);
    rewind(f);
    size_t size = (size_t)n, room = (size + 7) & ~(size_t)7;
    char *data = n < 0 ? NULL : calloc(1, room + 1);
    if (!data || fread(data, 1, size, f) != size)
        return fail(argv[2]);
    fclose(f);

    char id[300], strings[700];
    if (strlen(argv[2]) >= sizeof id) {
        fprintf(stderr, "binobj: %s: too long a name\n", argv[2]);
        return 1;
    }
    strcpy(id, argv[2]);
    for (char *p = id; *p; p++)
        if (!strchr("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ", *p))
            *p = '_';
    memset(strings, 0, sizeof strings);
    int a = 1, b = a + sprintf(strings + a, "_binary_%s_start", id) + 1;
    size_t strings_size = (size_t)(b + sprintf(strings + b, "_binary_%s_end", id) + 1);

    Elf64_Sym sym[3];
    memset(sym, 0, sizeof sym);
    sym[1].st_name = (Elf64_Word)a;
    sym[2].st_name = (Elf64_Word)b;
    sym[1].st_info = sym[2].st_info = ELF64_ST_INFO(STB_GLOBAL, STT_NOTYPE);
    sym[1].st_shndx = sym[2].st_shndx = 1;
    sym[2].st_value = size;

    Elf64_Ehdr e;
    Elf64_Shdr s[6];
    memset(&e, 0, sizeof e);
    memset(s, 0, sizeof s);
    size_t at = sizeof e;
#define SECTION(i, name, type, length, alignment) \
    (s[i].sh_name = name, s[i].sh_type = type, s[i].sh_offset = at, s[i].sh_size = length, \
     s[i].sh_addralign = alignment)
    SECTION(1, RODATA, SHT_PROGBITS, size, 16);         /* 64: a multiple of 16 */
    s[1].sh_flags = SHF_ALLOC;
    at += room;
    SECTION(2, SYMTAB, SHT_SYMTAB, sizeof sym, 8);
    s[2].sh_link = 3;
    s[2].sh_info = 1;
    s[2].sh_entsize = sizeof sym[0];
    at += sizeof sym;
    SECTION(3, STRTAB, SHT_STRTAB, strings_size, 1);
    at += strings_size;
    SECTION(4, SHSTRTAB, SHT_STRTAB, sizeof names, 1);
    at += sizeof names;
    SECTION(5, STACK, SHT_PROGBITS, 0, 1);
    size_t gap = -at & 7;
    at += gap;

    memcpy(e.e_ident, ELFMAG, SELFMAG);
    e.e_ident[EI_CLASS] = ELFCLASS64;
    e.e_ident[EI_DATA] = ELFDATA2LSB;
    e.e_ident[EI_VERSION] = EV_CURRENT;
    e.e_type = ET_REL;
    e.e_machine = EM_X86_64;
    e.e_version = EV_CURRENT;
    e.e_shoff = at;
    e.e_ehsize = sizeof e;
    e.e_shentsize = sizeof s[0];
    e.e_shnum = 6;
    e.e_shstrndx = 4;

    FILE *o = fopen(argv[1], "wb");
    if (!o)
        return fail(argv[1]);
    fwrite(&e, sizeof e, 1, o);
    fwrite(data, 1, room, o);
    fwrite(sym, sizeof sym, 1, o);
    fwrite(strings, 1, strings_size, o);
    fwrite(names, 1, sizeof names, o);
    fwrite("\0\0\0\0\0\0\0", 1, gap, o);
    fwrite(s, sizeof s, 1, o);
    if (ferror(o) | fclose(o))
        return fail(argv[1]);
    return 0;
}
