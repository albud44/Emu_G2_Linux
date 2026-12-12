/*
 * skin.c - read the HP .primeskin XML. The files are small and regular:
 * a line-oriented scan for the few elements we need is enough.
 *
 * Key rectangles are (x + xoffset, y + yoffset) scaled by xscale/yscale
 * from <keys>, in picture pixels. PC key names follow QKeySequence
 * ("F1", "Esc", "Shift+Return", "0x41", "²"...).
 *
 * Emu_G2_Linux: copied from Driver_usb_hp_prime/prime_emulator_linux/src,
 * with its log function replaced by stderr.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "skin.h"

#define logmsg(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))

/* Value of attribute `name` in the element starting at `p`, or NULL. */
static int attr(const char *p, const char *name, char *out, size_t n)
{
    const char *end = strchr(p, '>');
    char pat[64];
    const char *a, *q;

    snprintf(pat, sizeof(pat), " %s=\"", name);
    a = strstr(p, pat);
    if (!a || (end && a > end))
        return 0;
    a += strlen(pat);
    q = strchr(a, '"');
    if (!q || (size_t)(q - a) >= n)
        return 0;
    memcpy(out, a, (size_t)(q - a));
    out[q - a] = 0;
    return 1;
}

static double attr_num(const char *p, const char *name, double def)
{
    char v[64];

    return attr(p, name, v, sizeof(v)) ? atof(v) : def;
}

/* One UTF-8 character -> code point. */
static int utf8_char(const char *s)
{
    const unsigned char *u = (const unsigned char *)s;

    if (u[0] < 0x80)
        return u[0];
    if ((u[0] & 0xE0) == 0xC0)
        return (u[0] & 0x1F) << 6 | (u[1] & 0x3F);
    if ((u[0] & 0xF0) == 0xE0)
        return (u[0] & 0x0F) << 12 | (u[1] & 0x3F) << 6 | (u[2] & 0x3F);
    return -1;
}

static const struct { const char *name; int key; } names[] = {
    { "Esc", 0x01000000 }, { "Escape", 0x01000000 }, { "Tab", 0x01000001 },
    { "Backspace", 0x01000003 }, { "Return", 0x01000004 },
    { "Enter", 0x01000005 }, { "Ins", 0x01000006 }, { "Del", 0x01000007 },
    { "Clear", 0x0100000b }, { "Home", 0x01000010 }, { "End", 0x01000011 },
    { "Left", 0x01000012 }, { "Up", 0x01000013 }, { "Right", 0x01000014 },
    { "Down", 0x01000015 }, { "PgUp", 0x01000016 }, { "PgDown", 0x01000017 },
    { "Shift", 0x01000020 }, { "Help", 0x01000058 },
    { "Cancel", 0x01020001 }, { "Space", 0x20 },
};

/* QKeySequence string -> Qt key with modifiers, or -1. */
static int parse_key(const char *s)
{
    int mod = 0, c;
    size_t i;

    if (!strncmp(s, "Shift+", 6) && s[6]) {
        mod = QT_SHIFT;
        s += 6;
    }
    if (!strncmp(s, "0x", 2))
        return mod + (int)strtol(s, NULL, 16);
    if (s[0] == 'F' && s[1] >= '1' && s[1] <= '9')
        return mod + 0x01000030 + atoi(s + 1) - 1;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (!strcmp(s, names[i].name))
            return mod + names[i].key;
    c = utf8_char(s);
    if (c < 0)
        return -1;
    if (c >= 'a' && c <= 'z')
        c -= 32;
    return mod + c;
}

int skin_load(const char *path, struct skin *s)
{
    FILE *f = fopen(path, "r");
    char line[1024], v[256];
    double xoff = 0, yoff = 0, xs = 1, ys = 1;
    struct skin_key *k = NULL;

    if (!f) {
        logmsg("cannot open skin %s", path);
        return -1;
    }
    memset(s, 0, sizeof(*s));
    while (fgets(line, sizeof(line), f)) {
        char *p = strchr(line, '<');

        if (!p)
            continue;
        if (!strncmp(p, "<picture ", 9) && attr(p, "file", v, sizeof(v))) {
            snprintf(s->picture, sizeof(s->picture), "%s", v);
        } else if (!strncmp(p, "<picture_pressed", 16)
                   && attr(p, "file", v, sizeof(v))) {
            snprintf(s->pressed, sizeof(s->pressed), "%s", v);
        } else if (!strncmp(p, "<screen", 7)) {
            s->screen_x = (int)attr_num(p, "x", 0);
            s->screen_y = (int)attr_num(p, "y", 0);
            s->screen_w = (int)attr_num(p, "width", 320);
            s->screen_h = (int)attr_num(p, "height", 240);
        } else if (!strncmp(p, "<keys", 5)) {
            xoff = attr_num(p, "xoffset", 0);
            yoff = attr_num(p, "yoffset", 0);
            xs = attr_num(p, "xscale", 1);
            ys = attr_num(p, "yscale", 1);
        } else if (!strncmp(p, "<key ", 5)) {
            if (s->n_keys == SKIN_MAX_KEYS)
                break;
            k = &s->keys[s->n_keys++];
            k->code = (int)attr_num(p, "code", -1);
            k->x = (int)((attr_num(p, "x", 0) + xoff) * xs);
            k->y = (int)((attr_num(p, "y", 0) + yoff) * ys);
            k->w = (int)((attr_num(p, "x2", 0) + xoff) * xs) - k->x;
            k->h = (int)((attr_num(p, "y2", 0) + yoff) * ys) - k->y;
        } else if (k && (!strncmp(p, "<main ", 6) || !strncmp(p, "<alpha ", 7)
                         || !strncmp(p, "<shift ", 7)
                         || !strncmp(p, "<shalpha ", 9))
                   && attr(p, "code", v, sizeof(v))) {
            int q = parse_key(v);
            int kind = p[1] == 'm' ? BIND_MAIN : p[2] == 'l' ? BIND_ALPHA
                       : p[3] == 'a' ? BIND_SHALPHA : BIND_SHIFT;

            if (q >= 0 && k->n_bindings[kind] < SKIN_MAX_BINDINGS)
                k->bindings[kind][k->n_bindings[kind]++] = q;
        } else if (!strncmp(p, "</key>", 6)) {
            k = NULL;
        }
    }
    fclose(f);
    if (!s->picture[0] || !s->n_keys) {
        logmsg("skin %s: no picture or no keys", path);
        return -1;
    }
    return 0;
}

int skin_key_for(const struct skin *s, int qtkey)
{
    int i, j, kind;

    for (i = 0; i < s->n_keys; i++)
        for (kind = BIND_MAIN; kind <= BIND_ALPHA; kind++)
            for (j = 0; j < s->keys[i].n_bindings[kind]; j++)
                if (s->keys[i].bindings[kind][j] == qtkey)
                    return s->keys[i].code + SKIN_CODE_STRIDE * kind;
    return -1;
}

const struct skin_key *skin_key_at(const struct skin *s, int x, int y)
{
    int i;

    for (i = 0; i < s->n_keys; i++) {
        const struct skin_key *k = &s->keys[i];

        if (x >= k->x && x < k->x + k->w && y >= k->y && y < k->y + k->h)
            return k;
    }
    return NULL;
}
