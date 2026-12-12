/*
 * skin.h - the HP .primeskin files of the installation: picture, screen
 * placement, key rectangles and the PC keys bound to each calculator key.
 */
#ifndef SKIN_H
#define SKIN_H

#define SKIN_MAX_KEYS 64
#define SKIN_MAX_BINDINGS 12

/* Qt key codes with modifiers added, as QKeySequence values. */
#define QT_SHIFT 0x02000000

/* Binding lists of a key, in the order HPPrime.exe tries them. A match in
   list k sends code + 51 * k: the core reads 51..101 as the key with Shift
   and 102..152 as the key with Alpha. "shalpha" is read but never matched
   (0x18e00). */
enum { BIND_MAIN, BIND_SHIFT, BIND_ALPHA, BIND_SHALPHA, BIND_KINDS };
#define SKIN_CODE_STRIDE 51

struct skin_key {
    int code;              /* calculator key id, 0..50 */
    int x, y, w, h;        /* in the skin picture */
    int bindings[BIND_KINDS][SKIN_MAX_BINDINGS]; /* Qt key (+ QT_SHIFT) */
    int n_bindings[BIND_KINDS];
};

struct skin {
    char picture[256], pressed[256];   /* file names under images/ */
    int screen_x, screen_y, screen_w, screen_h;
    struct skin_key keys[SKIN_MAX_KEYS];
    int n_keys;
};

/* Parse a .primeskin file. 0, or -1 with a message. */
int skin_load(const char *path, struct skin *s);

/* Code to send for a Qt key (with QT_SHIFT if Shift is held), as
   HPPrime.exe computes it: first key in skin order whose main, shift or
   alpha list holds it, plus 51 per list; -1 if none. */
int skin_key_for(const struct skin *s, int qtkey);

/* Calculator key under a picture position, or -1. */
const struct skin_key *skin_key_at(const struct skin *s, int x, int y);

#endif
