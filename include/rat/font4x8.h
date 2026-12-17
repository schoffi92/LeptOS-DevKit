#pragma once

/*
 * font4x8 - LeptOS's own bitmap font: 4x8 pixel cells.
 *
 * Shared by the kernel console and user programs (the display server):
 * everything is static, so each includer gets its own copy (about 1 KiB).
 *
 * Each character is drawn below as 8 rows of 3 pixels ('#' = set); the
 * 4th column of the cell is always empty, as the gap between characters.
 * Row 0 is empty too (the gap between lines); capitals and digits use rows
 * 1-5, lowercase rows 2-5, and descenders (g j p q y , _) rows 6-7.
 *
 * Drawn for LeptOS, so there is no licence to worry about. 3 pixels is
 * not much width: M, N, W and friends are compromises.
 */

#include <stdint.h>

#define FONT_WIDTH  4
#define FONT_HEIGHT 8

struct font4x8_glyph {
    char row[8][4];         /* 3 characters + the terminating 0 per row */
};

static const struct font4x8_glyph font4x8_glyphs[95] = {
    /* ' ' */ { { "...", "...", "...", "...", "...", "...", "...", "..." } },
    /* '!' */ { { "...", ".#.", ".#.", ".#.", "...", ".#.", "...", "..." } },
    /* '"' */ { { "...", "#.#", "#.#", "...", "...", "...", "...", "..." } },
    /* '#' */ { { "...", "#.#", "###", "#.#", "###", "#.#", "...", "..." } },
    /* '$' */ { { "...", ".##", "##.", ".#.", ".##", "##.", "...", "..." } },
    /* '%' */ { { "...", "#.#", "..#", ".#.", "#..", "#.#", "...", "..." } },
    /* '&' */ { { "...", ".#.", "#.#", ".#.", "#.#", ".##", "...", "..." } },
    /* ''' */ { { "...", ".#.", ".#.", "...", "...", "...", "...", "..." } },
    /* '(' */ { { "...", "..#", ".#.", ".#.", ".#.", "..#", "...", "..." } },
    /* ')' */ { { "...", "#..", ".#.", ".#.", ".#.", "#..", "...", "..." } },
    /* '*' */ { { "...", "...", "#.#", ".#.", "#.#", "...", "...", "..." } },
    /* '+' */ { { "...", "...", ".#.", "###", ".#.", "...", "...", "..." } },
    /* ',' */ { { "...", "...", "...", "...", ".#.", ".#.", "#..", "..." } },
    /* '-' */ { { "...", "...", "...", "###", "...", "...", "...", "..." } },
    /* '.' */ { { "...", "...", "...", "...", "...", ".#.", "...", "..." } },
    /* '/' */ { { "...", "..#", "..#", ".#.", "#..", "#..", "...", "..." } },
    /* '0' */ { { "...", "###", "#.#", "#.#", "#.#", "###", "...", "..." } },
    /* '1' */ { { "...", ".#.", "##.", ".#.", ".#.", "###", "...", "..." } },
    /* '2' */ { { "...", "##.", "..#", ".#.", "#..", "###", "...", "..." } },
    /* '3' */ { { "...", "##.", "..#", ".#.", "..#", "##.", "...", "..." } },
    /* '4' */ { { "...", "#.#", "#.#", "###", "..#", "..#", "...", "..." } },
    /* '5' */ { { "...", "###", "#..", "##.", "..#", "##.", "...", "..." } },
    /* '6' */ { { "...", ".##", "#..", "###", "#.#", "###", "...", "..." } },
    /* '7' */ { { "...", "###", "..#", ".#.", ".#.", ".#.", "...", "..." } },
    /* '8' */ { { "...", "###", "#.#", "###", "#.#", "###", "...", "..." } },
    /* '9' */ { { "...", "###", "#.#", "###", "..#", "##.", "...", "..." } },
    /* ':' */ { { "...", "...", ".#.", "...", ".#.", "...", "...", "..." } },
    /* ';' */ { { "...", "...", ".#.", "...", ".#.", "#..", "...", "..." } },
    /* '<' */ { { "...", "..#", ".#.", "#..", ".#.", "..#", "...", "..." } },
    /* '=' */ { { "...", "...", "###", "...", "###", "...", "...", "..." } },
    /* '>' */ { { "...", "#..", ".#.", "..#", ".#.", "#..", "...", "..." } },
    /* '?' */ { { "...", "##.", "..#", ".#.", "...", ".#.", "...", "..." } },
    /* '@' */ { { "...", ".#.", "#.#", "###", "#..", ".##", "...", "..." } },
    /* 'A' */ { { "...", ".#.", "#.#", "###", "#.#", "#.#", "...", "..." } },
    /* 'B' */ { { "...", "##.", "#.#", "##.", "#.#", "##.", "...", "..." } },
    /* 'C' */ { { "...", ".##", "#..", "#..", "#..", ".##", "...", "..." } },
    /* 'D' */ { { "...", "##.", "#.#", "#.#", "#.#", "##.", "...", "..." } },
    /* 'E' */ { { "...", "###", "#..", "##.", "#..", "###", "...", "..." } },
    /* 'F' */ { { "...", "###", "#..", "##.", "#..", "#..", "...", "..." } },
    /* 'G' */ { { "...", ".##", "#..", "#.#", "#.#", ".##", "...", "..." } },
    /* 'H' */ { { "...", "#.#", "#.#", "###", "#.#", "#.#", "...", "..." } },
    /* 'I' */ { { "...", "###", ".#.", ".#.", ".#.", "###", "...", "..." } },
    /* 'J' */ { { "...", "..#", "..#", "..#", "#.#", ".#.", "...", "..." } },
    /* 'K' */ { { "...", "#.#", "#.#", "##.", "#.#", "#.#", "...", "..." } },
    /* 'L' */ { { "...", "#..", "#..", "#..", "#..", "###", "...", "..." } },
    /* 'M' */ { { "...", "#.#", "###", "###", "#.#", "#.#", "...", "..." } },
    /* 'N' */ { { "...", "##.", "#.#", "#.#", "#.#", "#.#", "...", "..." } },
    /* 'O' */ { { "...", ".#.", "#.#", "#.#", "#.#", ".#.", "...", "..." } },
    /* 'P' */ { { "...", "##.", "#.#", "##.", "#..", "#..", "...", "..." } },
    /* 'Q' */ { { "...", ".#.", "#.#", "#.#", "##.", ".##", "...", "..." } },
    /* 'R' */ { { "...", "##.", "#.#", "##.", "#.#", "#.#", "...", "..." } },
    /* 'S' */ { { "...", ".##", "#..", ".#.", "..#", "##.", "...", "..." } },
    /* 'T' */ { { "...", "###", ".#.", ".#.", ".#.", ".#.", "...", "..." } },
    /* 'U' */ { { "...", "#.#", "#.#", "#.#", "#.#", "###", "...", "..." } },
    /* 'V' */ { { "...", "#.#", "#.#", "#.#", "#.#", ".#.", "...", "..." } },
    /* 'W' */ { { "...", "#.#", "#.#", "###", "###", "#.#", "...", "..." } },
    /* 'X' */ { { "...", "#.#", "#.#", ".#.", "#.#", "#.#", "...", "..." } },
    /* 'Y' */ { { "...", "#.#", "#.#", ".#.", ".#.", ".#.", "...", "..." } },
    /* 'Z' */ { { "...", "###", "..#", ".#.", "#..", "###", "...", "..." } },
    /* '[' */ { { "...", "##.", "#..", "#..", "#..", "##.", "...", "..." } },
    /* '\' */ { { "...", "#..", "#..", ".#.", "..#", "..#", "...", "..." } },
    /* ']' */ { { "...", ".##", "..#", "..#", "..#", ".##", "...", "..." } },
    /* '^' */ { { "...", ".#.", "#.#", "...", "...", "...", "...", "..." } },
    /* '_' */ { { "...", "...", "...", "...", "...", "...", "###", "..." } },
    /* '`' */ { { "...", "#..", ".#.", "...", "...", "...", "...", "..." } },
    /* 'a' */ { { "...", "...", ".##", "#.#", "#.#", ".##", "...", "..." } },
    /* 'b' */ { { "...", "#..", "##.", "#.#", "#.#", "##.", "...", "..." } },
    /* 'c' */ { { "...", "...", ".##", "#..", "#..", ".##", "...", "..." } },
    /* 'd' */ { { "...", "..#", ".##", "#.#", "#.#", ".##", "...", "..." } },
    /* 'e' */ { { "...", "...", ".#.", "###", "#..", ".##", "...", "..." } },
    /* 'f' */ { { "...", "..#", ".#.", "###", ".#.", ".#.", "...", "..." } },
    /* 'g' */ { { "...", "...", ".##", "#.#", "#.#", ".##", "..#", "##." } },
    /* 'h' */ { { "...", "#..", "##.", "#.#", "#.#", "#.#", "...", "..." } },
    /* 'i' */ { { "...", ".#.", "...", ".#.", ".#.", ".#.", "...", "..." } },
    /* 'j' */ { { "...", "..#", "...", "..#", "..#", "..#", "#.#", ".#." } },
    /* 'k' */ { { "...", "#..", "#.#", "##.", "##.", "#.#", "...", "..." } },
    /* 'l' */ { { "...", "##.", ".#.", ".#.", ".#.", "###", "...", "..." } },
    /* 'm' */ { { "...", "...", "###", "###", "#.#", "#.#", "...", "..." } },
    /* 'n' */ { { "...", "...", "##.", "#.#", "#.#", "#.#", "...", "..." } },
    /* 'o' */ { { "...", "...", ".#.", "#.#", "#.#", ".#.", "...", "..." } },
    /* 'p' */ { { "...", "...", "##.", "#.#", "#.#", "##.", "#..", "#.." } },
    /* 'q' */ { { "...", "...", ".##", "#.#", "#.#", ".##", "..#", "..#" } },
    /* 'r' */ { { "...", "...", ".##", "#..", "#..", "#..", "...", "..." } },
    /* 's' */ { { "...", "...", ".##", "#..", "..#", "##.", "...", "..." } },
    /* 't' */ { { "...", ".#.", "###", ".#.", ".#.", "..#", "...", "..." } },
    /* 'u' */ { { "...", "...", "#.#", "#.#", "#.#", ".##", "...", "..." } },
    /* 'v' */ { { "...", "...", "#.#", "#.#", "#.#", ".#.", "...", "..." } },
    /* 'w' */ { { "...", "...", "#.#", "#.#", "###", "###", "...", "..." } },
    /* 'x' */ { { "...", "...", "#.#", ".#.", ".#.", "#.#", "...", "..." } },
    /* 'y' */ { { "...", "...", "#.#", "#.#", "#.#", ".##", "..#", "##." } },
    /* 'z' */ { { "...", "...", "###", "..#", ".#.", "###", "...", "..." } },
    /* '{' */ { { "...", ".##", ".#.", "##.", ".#.", ".##", "...", "..." } },
    /* '|' */ { { "...", ".#.", ".#.", ".#.", ".#.", ".#.", "...", "..." } },
    /* '}' */ { { "...", "##.", ".#.", ".##", ".#.", "##.", "...", "..." } },
    /* '~' */ { { "...", "...", ".##", "##.", "...", "...", "...", "..." } },
};

/* ---- Beyond ASCII (rat/charset.h's characters) ---------------------------
 *
 * An accented letter is its base letter with a mark on row 0 (row 1 stays
 * empty, between the mark and a small letter; a tall one -- b d h k l t --
 * keeps its row 1); a capital is squeezed into rows 2-5 first, by dropping
 * a row that repeats its neighbour. A cedilla or ogonek goes on rows 6-7.
 * The few letters that are not a letter plus a mark (sharp s, ae, l with a
 * stroke...) and the symbols are drawn as they are. Written by
 * tools/mkfont/font4x8_unicode.py from Unicode's decompositions; the
 * drawn ones are in that script: edit them there. */
enum { F4_NONE, F4_ACUTE, F4_GRAVE, F4_CIRC, F4_TILDE, F4_DIAER, F4_RING, F4_MACRON, F4_BREVE, F4_DOT, F4_CARON, F4_DACUTE, F4_CEDILLA, F4_OGONEK };

/* A mark above a letter: one row (row 0), and row 1 left empty, so the mark
   never runs into the letter's top (a diaeresis on a U would look like a
   taller U). One row of 3 pixels keeps the marks LeptOS's layouts type
   apart: acute ..#, double acute .##, grave #.., circumflex .#.,
   diaeresis #.#. Below a letter (cedilla, ogonek): rows 6 and 7. */
static const char font4x8_mark1[][4] = {
    "...",  /* none */
    "..#",  /* acute */
    "#..",  /* grave */
    ".#.",  /* circumflex */
    "##.",  /* tilde */
    "#.#",  /* diaeresis */
    ".#.",  /* ring */
    "###",  /* macron */
    "#.#",  /* breve */
    ".#.",  /* dot */
    ".#.",  /* caron */
    ".##",  /* double acute */
};
static const char font4x8_below[2][2][4] = {
    { ".#.", "##." },   /* cedilla */
    { "..#", ".##" },   /* ogonek */
};

struct font4x8_composed { uint16_t cp; char base; uint8_t mark; };
static const struct font4x8_composed font4x8_composed[] = {
    { 0x0C0, 'A', F4_GRAVE }, { 0x0C1, 'A', F4_ACUTE }, { 0x0C2, 'A', F4_CIRC },
    { 0x0C3, 'A', F4_TILDE }, { 0x0C4, 'A', F4_DIAER }, { 0x0C5, 'A', F4_RING },
    { 0x0C7, 'C', F4_CEDILLA }, { 0x0C8, 'E', F4_GRAVE }, { 0x0C9, 'E', F4_ACUTE },
    { 0x0CA, 'E', F4_CIRC }, { 0x0CB, 'E', F4_DIAER }, { 0x0CC, 'I', F4_GRAVE },
    { 0x0CD, 'I', F4_ACUTE }, { 0x0CE, 'I', F4_CIRC }, { 0x0CF, 'I', F4_DIAER },
    { 0x0D1, 'N', F4_TILDE }, { 0x0D2, 'O', F4_GRAVE }, { 0x0D3, 'O', F4_ACUTE },
    { 0x0D4, 'O', F4_CIRC }, { 0x0D5, 'O', F4_TILDE }, { 0x0D6, 'O', F4_DIAER },
    { 0x0D9, 'U', F4_GRAVE }, { 0x0DA, 'U', F4_ACUTE }, { 0x0DB, 'U', F4_CIRC },
    { 0x0DC, 'U', F4_DIAER }, { 0x0DD, 'Y', F4_ACUTE }, { 0x0E0, 'a', F4_GRAVE },
    { 0x0E1, 'a', F4_ACUTE }, { 0x0E2, 'a', F4_CIRC }, { 0x0E3, 'a', F4_TILDE },
    { 0x0E4, 'a', F4_DIAER }, { 0x0E5, 'a', F4_RING }, { 0x0E7, 'c', F4_CEDILLA },
    { 0x0E8, 'e', F4_GRAVE }, { 0x0E9, 'e', F4_ACUTE }, { 0x0EA, 'e', F4_CIRC },
    { 0x0EB, 'e', F4_DIAER }, { 0x0EC, 'i', F4_GRAVE }, { 0x0ED, 'i', F4_ACUTE },
    { 0x0EE, 'i', F4_CIRC }, { 0x0EF, 'i', F4_DIAER }, { 0x0F1, 'n', F4_TILDE },
    { 0x0F2, 'o', F4_GRAVE }, { 0x0F3, 'o', F4_ACUTE }, { 0x0F4, 'o', F4_CIRC },
    { 0x0F5, 'o', F4_TILDE }, { 0x0F6, 'o', F4_DIAER }, { 0x0F9, 'u', F4_GRAVE },
    { 0x0FA, 'u', F4_ACUTE }, { 0x0FB, 'u', F4_CIRC }, { 0x0FC, 'u', F4_DIAER },
    { 0x0FD, 'y', F4_ACUTE }, { 0x0FF, 'y', F4_DIAER }, { 0x100, 'A', F4_MACRON },
    { 0x101, 'a', F4_MACRON }, { 0x102, 'A', F4_BREVE }, { 0x103, 'a', F4_BREVE },
    { 0x104, 'A', F4_OGONEK }, { 0x105, 'a', F4_OGONEK }, { 0x106, 'C', F4_ACUTE },
    { 0x107, 'c', F4_ACUTE }, { 0x108, 'C', F4_CIRC }, { 0x109, 'c', F4_CIRC },
    { 0x10A, 'C', F4_DOT }, { 0x10B, 'c', F4_DOT }, { 0x10C, 'C', F4_CARON },
    { 0x10D, 'c', F4_CARON }, { 0x10E, 'D', F4_CARON }, { 0x10F, 'd', F4_CARON },
    { 0x112, 'E', F4_MACRON }, { 0x113, 'e', F4_MACRON }, { 0x114, 'E', F4_BREVE },
    { 0x115, 'e', F4_BREVE }, { 0x116, 'E', F4_DOT }, { 0x117, 'e', F4_DOT },
    { 0x118, 'E', F4_OGONEK }, { 0x119, 'e', F4_OGONEK }, { 0x11A, 'E', F4_CARON },
    { 0x11B, 'e', F4_CARON }, { 0x11C, 'G', F4_CIRC }, { 0x11D, 'g', F4_CIRC },
    { 0x11E, 'G', F4_BREVE }, { 0x11F, 'g', F4_BREVE }, { 0x120, 'G', F4_DOT },
    { 0x121, 'g', F4_DOT }, { 0x122, 'G', F4_CEDILLA }, { 0x123, 'g', F4_ACUTE },
    { 0x124, 'H', F4_CIRC }, { 0x125, 'h', F4_CIRC }, { 0x128, 'I', F4_TILDE },
    { 0x129, 'i', F4_TILDE }, { 0x12A, 'I', F4_MACRON }, { 0x12B, 'i', F4_MACRON },
    { 0x12C, 'I', F4_BREVE }, { 0x12D, 'i', F4_BREVE }, { 0x12E, 'I', F4_OGONEK },
    { 0x12F, 'i', F4_OGONEK }, { 0x130, 'I', F4_DOT }, { 0x134, 'J', F4_CIRC },
    { 0x135, 'j', F4_CIRC }, { 0x136, 'K', F4_CEDILLA }, { 0x137, 'k', F4_CEDILLA },
    { 0x139, 'L', F4_ACUTE }, { 0x13A, 'l', F4_ACUTE }, { 0x13B, 'L', F4_CEDILLA },
    { 0x13C, 'l', F4_CEDILLA }, { 0x13D, 'L', F4_CARON }, { 0x13E, 'l', F4_CARON },
    { 0x143, 'N', F4_ACUTE }, { 0x144, 'n', F4_ACUTE }, { 0x145, 'N', F4_CEDILLA },
    { 0x146, 'n', F4_CEDILLA }, { 0x147, 'N', F4_CARON }, { 0x148, 'n', F4_CARON },
    { 0x14C, 'O', F4_MACRON }, { 0x14D, 'o', F4_MACRON }, { 0x14E, 'O', F4_BREVE },
    { 0x14F, 'o', F4_BREVE }, { 0x150, 'O', F4_DACUTE }, { 0x151, 'o', F4_DACUTE },
    { 0x154, 'R', F4_ACUTE }, { 0x155, 'r', F4_ACUTE }, { 0x156, 'R', F4_CEDILLA },
    { 0x157, 'r', F4_CEDILLA }, { 0x158, 'R', F4_CARON }, { 0x159, 'r', F4_CARON },
    { 0x15A, 'S', F4_ACUTE }, { 0x15B, 's', F4_ACUTE }, { 0x15C, 'S', F4_CIRC },
    { 0x15D, 's', F4_CIRC }, { 0x15E, 'S', F4_CEDILLA }, { 0x15F, 's', F4_CEDILLA },
    { 0x160, 'S', F4_CARON }, { 0x161, 's', F4_CARON }, { 0x162, 'T', F4_CEDILLA },
    { 0x163, 't', F4_CEDILLA }, { 0x164, 'T', F4_CARON }, { 0x165, 't', F4_CARON },
    { 0x168, 'U', F4_TILDE }, { 0x169, 'u', F4_TILDE }, { 0x16A, 'U', F4_MACRON },
    { 0x16B, 'u', F4_MACRON }, { 0x16C, 'U', F4_BREVE }, { 0x16D, 'u', F4_BREVE },
    { 0x16E, 'U', F4_RING }, { 0x16F, 'u', F4_RING }, { 0x170, 'U', F4_DACUTE },
    { 0x171, 'u', F4_DACUTE }, { 0x172, 'U', F4_OGONEK }, { 0x173, 'u', F4_OGONEK },
    { 0x174, 'W', F4_CIRC }, { 0x175, 'w', F4_CIRC }, { 0x176, 'Y', F4_CIRC },
    { 0x177, 'y', F4_CIRC }, { 0x178, 'Y', F4_DIAER }, { 0x179, 'Z', F4_ACUTE },
    { 0x17A, 'z', F4_ACUTE }, { 0x17B, 'Z', F4_DOT }, { 0x17C, 'z', F4_DOT },
    { 0x17D, 'Z', F4_CARON }, { 0x17E, 'z', F4_CARON },
};

struct font4x8_drawn { uint16_t cp; struct font4x8_glyph g; };
static const struct font4x8_drawn font4x8_drawn[] = {
    { 0x00A0, { { "...", "...", "...", "...", "...", "...", "...", "..." } } },  /* no-break space */
    { 0x00A1, { { "...", ".#.", "...", ".#.", ".#.", ".#.", "...", "..." } } },  /* inverted exclamation mark */
    { 0x00A2, { { "...", ".#.", ".##", "#..", ".##", ".#.", "...", "..." } } },  /* cent sign */
    { 0x00A3, { { "...", ".##", ".#.", "###", ".#.", "###", "...", "..." } } },  /* pound sign */
    { 0x00A4, { { "...", "#.#", ".#.", "#.#", ".#.", "#.#", "...", "..." } } },  /* currency sign */
    { 0x00A5, { { "...", "#.#", ".#.", "###", ".#.", ".#.", "...", "..." } } },  /* yen sign */
    { 0x00A6, { { "...", ".#.", ".#.", "...", ".#.", ".#.", "...", "..." } } },  /* broken bar */
    { 0x00A7, { { "...", ".##", ".#.", "#.#", ".#.", "##.", "...", "..." } } },  /* section sign */
    { 0x00A8, { { "...", "#.#", "...", "...", "...", "...", "...", "..." } } },  /* diaeresis */
    { 0x00A9, { { "...", "###", "#..", "#..", "###", "...", "...", "..." } } },  /* copyright sign */
    { 0x00AA, { { "...", ".##", "#.#", ".##", "...", "###", "...", "..." } } },  /* feminine ordinal indicator */
    { 0x00AB, { { "...", "...", ".##", "##.", ".##", "...", "...", "..." } } },  /* left-pointing double angle quotation mark */
    { 0x00AC, { { "...", "...", "...", "###", "..#", "...", "...", "..." } } },  /* not sign */
    { 0x00AD, { { "...", "...", "...", "###", "...", "...", "...", "..." } } },  /* soft hyphen */
    { 0x00AE, { { "...", "###", "##.", "#.#", "###", "...", "...", "..." } } },  /* registered sign */
    { 0x00AF, { { "###", "...", "...", "...", "...", "...", "...", "..." } } },  /* macron */
    { 0x00B0, { { "...", ".#.", "#.#", ".#.", "...", "...", "...", "..." } } },  /* degree sign */
    { 0x00B1, { { "...", ".#.", "###", ".#.", "...", "###", "...", "..." } } },  /* plus-minus sign */
    { 0x00B2, { { "...", "##.", ".#.", "###", "...", "...", "...", "..." } } },  /* superscript two */
    { 0x00B3, { { "...", "##.", ".##", "##.", "...", "...", "...", "..." } } },  /* superscript three */
    { 0x00B4, { { "...", "..#", ".#.", "...", "...", "...", "...", "..." } } },  /* acute accent */
    { 0x00B5, { { "...", "...", "#.#", "#.#", "#.#", "###", "#..", "#.." } } },  /* micro sign */
    { 0x00B6, { { "...", "###", "###", ".##", ".##", ".##", "...", "..." } } },  /* pilcrow sign */
    { 0x00B7, { { "...", "...", "...", ".#.", "...", "...", "...", "..." } } },  /* middle dot */
    { 0x00B8, { { "...", "...", "...", "...", "...", ".#.", "##.", "..." } } },  /* cedilla */
    { 0x00B9, { { "...", ".#.", "##.", ".#.", "...", "...", "...", "..." } } },  /* superscript one */
    { 0x00BA, { { "...", ".#.", "#.#", ".#.", "...", "###", "...", "..." } } },  /* masculine ordinal indicator */
    { 0x00BB, { { "...", "...", "##.", ".##", "##.", "...", "...", "..." } } },  /* right-pointing double angle quotation mark */
    { 0x00BF, { { "...", ".#.", "...", ".#.", "#..", ".##", "...", "..." } } },  /* inverted question mark */
    { 0x00C6, { { "...", ".##", "##.", "###", "##.", "###", "...", "..." } } },  /* latin capital letter ae */
    { 0x00D0, { { "...", "##.", "#.#", "###", "#.#", "##.", "...", "..." } } },  /* latin capital letter eth */
    { 0x00D7, { { "...", "...", "#.#", ".#.", "#.#", "...", "...", "..." } } },  /* multiplication sign */
    { 0x00D8, { { "...", ".##", "#.#", "#.#", "#.#", "##.", "...", "..." } } },  /* latin capital letter o with stroke */
    { 0x00DE, { { "...", "#..", "##.", "#.#", "##.", "#..", "...", "..." } } },  /* latin capital letter thorn */
    { 0x00DF, { { "...", ".#.", "#.#", "##.", "#.#", "##.", "#..", "..." } } },  /* latin small letter sharp s */
    { 0x00E6, { { "...", "...", "###", ".##", "##.", "###", "...", "..." } } },  /* latin small letter ae */
    { 0x00F0, { { "...", ".##", ".#.", ".##", "#.#", ".#.", "...", "..." } } },  /* latin small letter eth */
    { 0x00F7, { { "...", ".#.", "...", "###", "...", ".#.", "...", "..." } } },  /* division sign */
    { 0x00F8, { { "...", "...", ".##", "#.#", "#.#", "##.", "...", "..." } } },  /* latin small letter o with stroke */
    { 0x00FE, { { "...", "#..", "##.", "#.#", "#.#", "##.", "#..", "#.." } } },  /* latin small letter thorn */
    { 0x0110, { { "...", "##.", "#.#", "###", "#.#", "##.", "...", "..." } } },  /* latin capital letter d with stroke */
    { 0x0111, { { "...", ".##", ".##", "#.#", "#.#", ".##", "...", "..." } } },  /* latin small letter d with stroke */
    { 0x0126, { { "...", "#.#", "###", "###", "#.#", "#.#", "...", "..." } } },  /* latin capital letter h with stroke */
    { 0x0127, { { "...", "##.", "##.", "#.#", "#.#", "#.#", "...", "..." } } },  /* latin small letter h with stroke */
    { 0x0131, { { "...", "...", "...", ".#.", ".#.", ".#.", "...", "..." } } },  /* latin small letter dotless i */
    { 0x0138, { { "...", "...", "#.#", "##.", "##.", "#.#", "...", "..." } } },  /* latin small letter kra */
    { 0x0141, { { "...", "#..", "#..", "##.", "#..", "###", "...", "..." } } },  /* latin capital letter l with stroke */
    { 0x0142, { { "...", "##.", ".#.", ".##", ".#.", "###", "...", "..." } } },  /* latin small letter l with stroke */
    { 0x0152, { { "...", ".##", "#.#", "###", "#.#", ".##", "...", "..." } } },  /* latin capital ligature oe */
    { 0x0153, { { "...", "...", ".##", "###", "##.", "###", "...", "..." } } },  /* latin small ligature oe */
    { 0x02C6, { { "...", ".#.", "#.#", "...", "...", "...", "...", "..." } } },  /* modifier letter circumflex accent */
    { 0x02C7, { { "...", "#.#", ".#.", "...", "...", "...", "...", "..." } } },  /* caron */
    { 0x02D8, { { "...", "#.#", "###", "...", "...", "...", "...", "..." } } },  /* breve */
    { 0x02D9, { { "...", "...", ".#.", "...", "...", "...", "...", "..." } } },  /* dot above */
    { 0x02DA, { { "...", ".#.", "#.#", ".#.", "...", "...", "...", "..." } } },  /* ring above */
    { 0x02DB, { { "...", "...", "...", "...", "...", ".#.", "..#", "..." } } },  /* ogonek */
    { 0x02DC, { { "...", "##.", ".##", "...", "...", "...", "...", "..." } } },  /* small tilde */
    { 0x02DD, { { "...", "#.#", "#.#", "...", "...", "...", "...", "..." } } },  /* double acute accent */
    { 0x2013, { { "...", "...", "...", "###", "...", "...", "...", "..." } } },  /* en dash */
    { 0x2014, { { "...", "...", "...", "###", "...", "...", "...", "..." } } },  /* em dash */
    { 0x2018, { { "...", "..#", ".#.", "...", "...", "...", "...", "..." } } },  /* left single quotation mark */
    { 0x2019, { { "...", ".#.", "#..", "...", "...", "...", "...", "..." } } },  /* right single quotation mark */
    { 0x201A, { { "...", "...", "...", "...", ".#.", "#..", "...", "..." } } },  /* single low-9 quotation mark */
    { 0x201C, { { "...", "#.#", "#.#", "...", "...", "...", "...", "..." } } },  /* left double quotation mark */
    { 0x201D, { { "...", "#.#", "#.#", "...", "...", "...", "...", "..." } } },  /* right double quotation mark */
    { 0x201E, { { "...", "...", "...", "...", "#.#", "#.#", "...", "..." } } },  /* double low-9 quotation mark */
    { 0x2022, { { "...", "...", "...", ".#.", "###", ".#.", "...", "..." } } },  /* bullet */
    { 0x2026, { { "...", "...", "...", "...", "...", "#.#", "...", "..." } } },  /* horizontal ellipsis */
    { 0x2039, { { "...", "...", "..#", ".#.", "..#", "...", "...", "..." } } },  /* single left-pointing angle quotation mark */
    { 0x203A, { { "...", "...", "#..", ".#.", "#..", "...", "...", "..." } } },  /* single right-pointing angle quotation mark */
    { 0x20AC, { { "...", ".##", "###", "#..", "###", ".##", "...", "..." } } },  /* euro sign */
};

/* For characters the font does not have (control characters, bytes above
   126): a small box, so they are visible instead of silently missing. */
static const struct font4x8_glyph font4x8_unknown = {
    { "...", "###", "#.#", "#.#", "#.#", "###", "...", "..." }
};

/* Row y (0..7) of character c: 4 bits, bit 3 = the leftmost pixel. */
static inline uint8_t font4x8_row(char c, int y)
{
    unsigned char uc = (unsigned char)c;
    const struct font4x8_glyph *g =
        (uc >= 32 && uc <= 126) ? &font4x8_glyphs[uc - 32] : &font4x8_unknown;
    const char *r = g->row[y & 7];
    return (uint8_t)((r[0] == '#') << 3 | (r[1] == '#') << 2 | (r[2] == '#') << 1);
}


/* ---- Rows of any character --------------------------------------------- */

static inline uint8_t font4x8_bits(const char *r)
{
    return (uint8_t)((r[0] == '#') << 3 | (r[1] == '#') << 2 | (r[2] == '#') << 1);
}

static inline int font4x8_same(const char *a, const char *b)
{
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

/* Row y (0..7) of the character with code point cp, as font4x8_row: the
   ASCII glyphs, the drawn ones, an accented letter built from its base and
   mark, or the box for anything else. */
static inline uint8_t font4x8_row_cp(uint32_t cp, int y)
{
    y &= 7;
    if (cp < 0x80)
        return font4x8_row((char)cp, y);

    int lo = 0, hi = (int)(sizeof font4x8_drawn / sizeof font4x8_drawn[0]) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (font4x8_drawn[mid].cp == cp)
            return font4x8_bits(font4x8_drawn[mid].g.row[y]);
        if (font4x8_drawn[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }

    const struct font4x8_composed *c = 0;
    lo = 0;
    hi = (int)(sizeof font4x8_composed / sizeof font4x8_composed[0]) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (font4x8_composed[mid].cp == cp) { c = &font4x8_composed[mid]; break; }
        if (font4x8_composed[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    if (!c)
        return font4x8_bits(font4x8_unknown.row[y]);

    const struct font4x8_glyph *b = &font4x8_glyphs[c->base - 32];
    int m = c->mark;
    if (m == F4_CEDILLA || m == F4_OGONEK)          /* below the letter */
        return font4x8_bits(y >= 6 ? font4x8_below[m - F4_CEDILLA][y - 6] : b->row[y]);
    char base = c->base;
    if (y == 0)
        return font4x8_bits(font4x8_mark1[m]);
    if (base == 'b' || base == 'd' || base == 'f' || base == 'h' || base == 'k' ||
        base == 'l' || base == 't')                 /* tall: its row 1 stays */
        return font4x8_bits(b->row[y]);
    if (y == 1)
        return 0;                                   /* the gap under the mark */
    if (!(base >= 'A' && base <= 'Z') || y > 5)
        return font4x8_bits(b->row[y]);             /* small: rows 2-5 are free of it */

    /* A capital: rows 1-5 into rows 2-5, without one row that repeats the
       one above it (the lowest such), or row 4 if none does. */
    int drop = 4;
    for (int i = 5; i >= 2; i--)
        if (font4x8_same(b->row[i], b->row[i - 1])) { drop = i; break; }
    int k = y - 2, src = 1;
    for (;; src++) {
        if (src == drop)
            continue;
        if (k == 0)
            break;
        k--;
    }
    return font4x8_bits(b->row[src]);
}
