/* keys.c - keysyms and scancodes: see keys.h. */
#include <stddef.h>
#include <string.h>

#include "keys.h"

struct keymap_entry { uint8_t scancode, level, dead; uint16_t ch; };
#include "keymaps.h"

#define N(a) (sizeof(a) / sizeof((a)[0]))
static const struct { const char *name; const struct keymap_entry *map; size_t n; } layouts[] = {
    { "us", keymap_us, N(keymap_us) }, { "uk", keymap_uk, N(keymap_uk) },
    { "de", keymap_de, N(keymap_de) }, { "fr", keymap_fr, N(keymap_fr) },
    { "hu", keymap_hu, N(keymap_hu) },
};

/* Keys that type no character of the layout's. Where two keysyms share a
   key, the first is the one key_special gives. */
static const struct { uint32_t keysym; uint8_t scancode, extended; } specials[] = {
    { 0xFF08, 0x0E, 0 }, { 0xFF09, 0x0F, 0 }, { 0xFE20, 0x0F, 0 },      /* BackSpace Tab ISO_Left_Tab */
    { 0xFF0D, 0x1C, 0 }, { 0xFF0A, 0x1C, 0 }, { 0xFF1B, 0x01, 0 },      /* Return Linefeed Escape */
    { 0xFFFF, 0x53, 1 }, { 0xFF63, 0x52, 1 },                           /* Delete Insert */
    { 0xFF50, 0x47, 1 }, { 0xFF57, 0x4F, 1 },                           /* Home End */
    { 0xFF55, 0x49, 1 }, { 0xFF56, 0x51, 1 },                           /* Page_Up Page_Down */
    { 0xFF51, 0x4B, 1 }, { 0xFF52, 0x48, 1 },                           /* Left Up */
    { 0xFF53, 0x4D, 1 }, { 0xFF54, 0x50, 1 },                           /* Right Down */
    { 0xFFE1, 0x2A, 0 }, { 0xFFE2, 0x36, 0 },                           /* Shift_L _R */
    { 0xFFE3, 0x1D, 0 }, { 0xFFE4, 0x1D, 1 },                           /* Control_L _R */
    { 0xFFE9, 0x38, 0 }, { 0xFFE7, 0x38, 0 },                           /* Alt_L Meta_L */
    { 0xFFEA, 0x38, 1 }, { 0xFFE8, 0x38, 1 },                           /* Alt_R Meta_R */
    { 0xFE03, 0x38, 1 }, { 0xFF7E, 0x38, 1 },                           /* ISO_Level3_Shift Mode_switch */
    { 0xFFEB, 0x5B, 1 }, { 0xFFEC, 0x5C, 1 }, { 0xFF67, 0x5D, 1 },      /* Super_L _R Menu */
    { 0xFFED, 0x5B, 1 }, { 0xFFEE, 0x5C, 1 },                           /* Hyper_L _R */
    { 0xFFBE, 0x3B, 0 }, { 0xFFBF, 0x3C, 0 }, { 0xFFC0, 0x3D, 0 },      /* F1... */
    { 0xFFC1, 0x3E, 0 }, { 0xFFC2, 0x3F, 0 }, { 0xFFC3, 0x40, 0 },
    { 0xFFC4, 0x41, 0 }, { 0xFFC5, 0x42, 0 }, { 0xFFC6, 0x43, 0 },
    { 0xFFC7, 0x44, 0 }, { 0xFFC8, 0x57, 0 }, { 0xFFC9, 0x58, 0 },      /* ...F12 */
    { 0xFF61, 0x37, 1 }, { 0xFF15, 0x37, 1 },                           /* Print Sys_Req */
    { 0xFF14, 0x46, 0 },                                                /* Scroll_Lock */
    { 0xFFE5, 0x3A, 0 }, { 0xFF7F, 0x45, 0 },                           /* Caps_Lock Num_Lock */
    { 0xFF8D, 0x1C, 1 }, { 0xFFAF, 0x35, 1 },                           /* KP_Enter KP_Divide */
    { 0xFFAA, 0x37, 0 }, { 0xFFAD, 0x4A, 0 }, { 0xFFAB, 0x4E, 0 },      /* KP_Multiply Subtract Add */
};

/* The keypad without Num Lock: the same as the keys between it and the
   letters. With it (KP_0 to KP_9, KP_Decimal), its keysyms are characters. */
static const uint16_t keypad[][2] = {
    { 0xFF95, 0xFF50 }, { 0xFF96, 0xFF51 }, { 0xFF97, 0xFF52 }, { 0xFF98, 0xFF53 },
    { 0xFF99, 0xFF54 }, { 0xFF9A, 0xFF55 }, { 0xFF9B, 0xFF56 }, { 0xFF9C, 0xFF57 },
    { 0xFF9E, 0xFF63 }, { 0xFF9F, 0xFFFF },
};

/* Latin-2 keysyms (0x1A1..0x1FF) that are not Latin-1 characters. */
static const uint16_t latin2[][2] = {
    { 0x1A1, 0x104 }, { 0x1A2, 0x2D8 }, { 0x1A3, 0x141 }, { 0x1A5, 0x13D }, { 0x1A6, 0x15A },
    { 0x1A9, 0x160 }, { 0x1AA, 0x15E }, { 0x1AB, 0x164 }, { 0x1AC, 0x179 }, { 0x1AE, 0x17D },
    { 0x1AF, 0x17B }, { 0x1B1, 0x105 }, { 0x1B2, 0x2DB }, { 0x1B3, 0x142 }, { 0x1B5, 0x13E },
    { 0x1B6, 0x15B }, { 0x1B7, 0x2C7 }, { 0x1B9, 0x161 }, { 0x1BA, 0x15F }, { 0x1BB, 0x165 },
    { 0x1BC, 0x17A }, { 0x1BD, 0x2DD }, { 0x1BE, 0x17E }, { 0x1BF, 0x17C }, { 0x1C0, 0x154 },
    { 0x1C3, 0x102 }, { 0x1C5, 0x139 }, { 0x1C6, 0x106 }, { 0x1C8, 0x10C }, { 0x1CA, 0x118 },
    { 0x1CC, 0x11A }, { 0x1CF, 0x10E }, { 0x1D0, 0x110 }, { 0x1D1, 0x143 }, { 0x1D2, 0x147 },
    { 0x1D5, 0x150 }, { 0x1D8, 0x158 }, { 0x1D9, 0x16E }, { 0x1DB, 0x170 }, { 0x1DE, 0x162 },
    { 0x1E0, 0x155 }, { 0x1E3, 0x103 }, { 0x1E5, 0x13A }, { 0x1E6, 0x107 }, { 0x1E8, 0x10D },
    { 0x1EA, 0x119 }, { 0x1EC, 0x11B }, { 0x1EF, 0x10F }, { 0x1F0, 0x111 }, { 0x1F1, 0x144 },
    { 0x1F2, 0x148 }, { 0x1F5, 0x151 }, { 0x1F8, 0x159 }, { 0x1F9, 0x16F }, { 0x1FB, 0x171 },
    { 0x1FE, 0x163 }, { 0x1FF, 0x2D9 },
};

/* Letters with an accent, for the layouts where it is a dead key. */
static const struct { uint16_t accent; const char *letters; const uint16_t *with; } accents[] = {
    { 0x5E, "aeiouAEIOU", (const uint16_t[]){ 0xE2, 0xEA, 0xEE, 0xF4, 0xFB, 0xC2, 0xCA, 0xCE, 0xD4, 0xDB } },
    { 0xB4, "aeiouyAEIOUY", (const uint16_t[]){ 0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xFD, 0xC1, 0xC9, 0xCD, 0xD3, 0xDA, 0xDD } },
    { 0x60, "aeiouAEIOU", (const uint16_t[]){ 0xE0, 0xE8, 0xEC, 0xF2, 0xF9, 0xC0, 0xC8, 0xCC, 0xD2, 0xD9 } },
    { 0xA8, "aeiouyAEIOU", (const uint16_t[]){ 0xE4, 0xEB, 0xEF, 0xF6, 0xFC, 0xFF, 0xC4, 0xCB, 0xCF, 0xD6, 0xDC } },
};

/* XK_dead_*: the accent it would show. */
static uint32_t dead_accent(uint32_t keysym)
{
    switch (keysym) {
    case 0xFE50: return 0x60;
    case 0xFE51: return 0xB4;
    case 0xFE52: return 0x5E;
    case 0xFE57: return 0xA8;
    default: return 0;
    }
}

static uint32_t char_of(uint32_t keysym)
{
    if ((keysym >= 0x20 && keysym <= 0x7E) || (keysym >= 0xA0 && keysym <= 0xFF)) return keysym;
    if ((keysym & 0xFF000000) == 0x01000000) return keysym & 0xFFFFFF;
    if (keysym == 0x20AC) return 0x20AC;
    if (keysym >= 0xFFB0 && keysym <= 0xFFB9) return '0' + keysym - 0xFFB0;     /* KP_0... */
    if (keysym == 0xFFAE) return '.';                                           /* KP_Decimal */
    if (keysym == 0xFFAC) return ',';                                           /* KP_Separator */
    if (keysym == 0xFFBD) return '=';                                           /* KP_Equal */
    if (keysym == 0xFF80) return ' ';                                           /* KP_Space */
    for (size_t i = 0; i < N(latin2); i++) if (latin2[i][0] == keysym) return latin2[i][1];
    return 0;
}

static const struct keymap_entry *find(const struct keymap_entry *map, size_t n, uint32_t ch, int dead)
{
    for (size_t i = 0; i < n; i++) if (map[i].ch == ch && map[i].dead == dead) return &map[i];
    return NULL;
}
static struct stroke of(const struct keymap_entry *e)
{
    return (struct stroke){ e->scancode, 0, e->level };
}

int key_strokes(const char *layout, uint32_t keysym, struct stroke out[2])
{
    for (size_t i = 0; i < N(keypad); i++) if (keypad[i][0] == keysym) keysym = keypad[i][1];
    for (size_t i = 0; i < N(specials); i++)
        if (specials[i].keysym == keysym) {
            out[0] = (struct stroke){ specials[i].scancode, specials[i].extended, KEY_ANY };
            return 1;
        }

    size_t l = 0;
    for (size_t i = 0; i < N(layouts); i++) if (strcmp(layouts[i].name, layout) == 0) l = i;
    const struct keymap_entry *map = layouts[l].map, *e, *e2;
    size_t n = layouts[l].n;

    uint32_t ch = dead_accent(keysym);
    if (ch) {
        if (!(e = find(map, n, ch, 1))) return 0;
        out[0] = of(e);
        return 1;
    }
    ch = char_of(keysym);
    if (ch == 0xA0) ch = ' ';
    if (!ch) return 0;
    if (ch == ' ') { out[0] = (struct stroke){ 0x39, 0, KEY_ANY }; return 1; }
    if ((e = find(map, n, ch, 0))) { out[0] = of(e); return 1; }
    if ((e = find(map, n, ch, 1))) {
        out[0] = of(e);
        out[1] = (struct stroke){ 0x39, 0, 0 };
        return 2;
    }
    for (size_t i = 0; i < N(accents); i++)
        for (size_t k = 0; accents[i].letters[k]; k++)
            if (accents[i].with[k] == ch && (e = find(map, n, accents[i].accent, 1)) &&
                (e2 = find(map, n, accents[i].letters[k], 0))) {
                out[0] = of(e);
                out[1] = of(e2);
                return 2;
            }
    return 0;
}

uint32_t key_special(int scancode, int extended)
{
    for (size_t i = 0; i < N(specials); i++)
        if (specials[i].scancode == scancode && specials[i].extended == extended)
            return specials[i].keysym;
    /* the keypad: LeptOS says what it typed; without Num Lock, the keys
       that the extended ones copy */
    if (!extended && scancode >= 0x47 && scancode <= 0x53) return key_special(scancode, 1);
    return 0;
}

uint32_t key_of_char(uint32_t ch)
{
    if ((ch >= 0x20 && ch <= 0x7E) || (ch >= 0xA0 && ch <= 0xFF) || ch == 0x20AC) return ch;
    return ch > 0xFF ? 0x01000000 | ch : 0;
}
