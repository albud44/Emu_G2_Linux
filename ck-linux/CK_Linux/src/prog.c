/*
 * prog.c - what a program file is sent as (prog.h).
 *
 * A program in HP's format is a tree. From byte 12 on come nodes
 * [length:u32le][tag:u32le][value], the length counting the tag, with no
 * alignment; the tag's low byte is the value's type (05/85 integer,
 * 0b/8b name, 9b source, 21 raw data). Three integers come first, then
 * sections, each a run of records [length:u32le][nodes]: names exported
 * (0100023e), functions (014000be: name, flags, source), resources
 * (0180013e: name, flags, data), then compiled code (0240028e).
 */
#include <stdlib.h>
#include <string.h>

#include "prog.h"
#include "log.h"
#include "util.h"

#define SEC_FUNCTIONS 0x014000beu
#define SEC_RESOURCES 0x0180013eu

static const uint8_t magic[4] = { 0x7c, 0x61, 0x8a, 0xb2 };
static const uint8_t binary_form[6] = { 0, 0, 0x66, 0xf3, 0xe3, 0x2b };

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

/* Bytes of the UTF-16 string at s, up to its first zero unit (or size,
   rounded down to whole units). */
static size_t wlen(const uint8_t *s, size_t size)
{
    size_t i;

    for (i = 0; i + 1 < size; i += 2)
        if (!s[i] && !s[i + 1])
            return i;
    return size & ~(size_t)1;
}

/* A function or a resource of the program. */
struct item {
    const uint8_t *name;
    size_t nlen;           /* bytes, without a zero */
    uint32_t flags;
    const uint8_t *data;
    size_t size;           /* a function's source: bytes, without a zero */
};

struct program {
    struct item *items[2]; /* 0: functions, 1: resources */
    size_t n[2];
};

/* The next node of [p, end): its tag, value and size; 0, or -1 if it does
   not fit. */
static int node(const uint8_t **p, const uint8_t *end, uint32_t *tag,
                const uint8_t **val, size_t *size)
{
    uint32_t len;

    if (end - *p < 8 || (len = le32(*p)) < 4 || (size_t)(end - *p) - 4 < len)
        return -1;
    *tag = le32(*p + 4);
    *val = *p + 8;
    *size = len - 4;
    *p += 4 + len;
    return 0;
}

static int read_section(struct program *pg, int which, const uint8_t *p,
                        const uint8_t *end)
{
    while (p < end) {
        const uint8_t *r, *rend, *val;
        struct item it = { 0 }, *grown;
        uint32_t rl, tag;
        size_t size;

        if (end - p < 4 || (rl = le32(p)) > (size_t)(end - p) - 4)
            return -1;
        r = p + 4;
        rend = r + rl;
        p = rend;
        while (r < rend) {
            if (node(&r, rend, &tag, &val, &size))
                return -1;
            switch (tag & 0xff) {
            case 0x0b: case 0x8b:
                it.name = val;
                it.nlen = wlen(val, size);
                break;
            case 0x05: case 0x85:
                if (size >= 4)
                    it.flags = le32(val);
                break;
            default:
                it.data = val;
                it.size = which == 0 ? wlen(val, size) : size;
            }
        }
        if (!(grown = realloc(pg->items[which],
                              (pg->n[which] + 1) * sizeof(*grown))))
            fatal("out of memory");
        pg->items[which] = grown;
        grown[pg->n[which]++] = it;
    }
    return 0;
}

static int read_program(struct program *pg, const uint8_t *d, size_t size)
{
    const uint8_t *p = d + 12, *end = d + size, *val;
    uint32_t tag;
    size_t n;

    memset(pg, 0, sizeof(*pg));
    while (p < end) {
        if (node(&p, end, &tag, &val, &n))
            return -1;
        if (tag == SEC_FUNCTIONS || tag == SEC_RESOURCES)
            if (read_section(pg, tag == SEC_RESOURCES, val, val + n))
                return -1;
    }
    return 0;
}

/* 0x173ad0 on a program read from HP's format. */
static uint8_t *from_hp(const uint8_t *d, size_t size, size_t *n)
{
    struct program pg;
    uint8_t *out = NULL, *o;
    size_t total, i;
    int w;

    if (read_program(&pg, d, size)) {
        logmsg("program in HP's format that cannot be read");
        goto done;
    }
    if (!pg.n[0] && !pg.n[1]) {
        total = 2;
        if (!(out = calloc(1, total)))
            fatal("out of memory");
    } else if (pg.n[0] == 1 && !pg.n[1] && !(pg.items[0][0].flags & 0xe)) {
        total = pg.items[0][0].size + 2;
        if (!(out = malloc(total)))
            fatal("out of memory");
        memcpy(out, pg.items[0][0].data, total - 2);
        out[total - 2] = out[total - 1] = 0;
    } else {
        /* the header's two words (CProgram+0x48, +0x4c) are 0 on every
           program seen, and their place in HP's format is not known */
        total = 14;
        for (w = 0; w < 2; w++)
            for (i = 0; i < pg.n[w]; i++)
                total += 14 + pg.items[w][i].nlen + pg.items[w][i].size;
        if (!(out = calloc(1, total)))
            fatal("out of memory");
        memcpy(out, binary_form, sizeof(binary_form));
        o = out + 14;
        for (w = 0; w < 2; w++) {
            for (i = 0; i < pg.n[w]; i++) {
                struct item *it = &pg.items[w][i];
                size_t rec = 14 + it->nlen + it->size;

                put_be32(o, (uint32_t)rec);
                put_be32(o + 4, (uint32_t)w);
                put_be32(o + 8, it->flags);
                memcpy(o + 12, it->name, it->nlen);
                o[12 + it->nlen] = o[13 + it->nlen] = 0;
                memcpy(o + 14 + it->nlen, it->data, it->size);
                o += rec;
            }
        }
    }
    *n = total;
done:
    free(pg.items[0]);
    free(pg.items[1]);
    return out;
}

/* How a file that is not a compiled program is read, as 0x3d560 reads
   it: by its BOM (looked for before the first NUL byte, as Qt's
   codecForUtfText sees it), else UTF-16 if at least 3 bytes of one parity
   are NUL (big-endian if more even ones), else strict UTF-8. -1 for
   UTF-8, else 1 if big-endian; *bom: the bytes of the BOM. */
static int text_order(const uint8_t *d, size_t size, size_t *bom)
{
    size_t head = strnlen((const char *)d, size), i, even = 0, odd = 0;

    *bom = 0;
    if (head >= 2 && d[0] == 0xfe && d[1] == 0xff)
        return *bom = 2, 1;
    if (head >= 2 && d[0] == 0xff && d[1] == 0xfe)
        return *bom = 2, 0;
    if (head >= 3 && d[0] == 0xef && d[1] == 0xbb && d[2] == 0xbf)
        return *bom = 3, -1;
    if (size / 2 > 4) {
        for (i = 0; i + 1 < size; i += 2) {
            even += !d[i];
            odd += !d[i + 1];
        }
        if (odd < even ? even >= 3 : odd >= 3)
            return odd < even;
    }
    return -1;
}

/* The text of such a file, then, as 0x173ad0 does with it, up to its
   first zero unit and a zero. */
static uint8_t *from_text(const uint8_t *d, size_t size, size_t *n)
{
    size_t i, len, bom;
    uint16_t *w = malloc((size + 1) * sizeof(uint16_t));
    uint8_t *out;
    int big = text_order(d, size, &bom);
    long m;

    if (!w)
        fatal("out of memory");
    d += bom;
    size -= bom;
    if (big >= 0) {
        for (i = 0, len = 0; i + 1 < size; i += 2)
            w[len++] = big ? d[i] << 8 | d[i + 1] : d[i + 1] << 8 | d[i];
    } else if ((m = utf8_strict_to_utf16(d, size, w)) >= 0) {
        len = (size_t)m;
    } else {
        logmsg("not a compiled program, nor text in UTF-8, or UTF-8/"
               "UTF-16 with a BOM");
        free(w);
        return NULL;
    }
    for (i = 0; i < len && w[i]; i++)
        ;
    if (!i) {
        /* the CK sends an empty program, or crashes on a file of zeros
           (scanner/Scanner_memory.hpprgm, 2026-10-29): nothing is sent */
        logmsg("a file whose text is empty: not sent");
        free(w);
        return NULL;
    }
    len = i;
    if (!(out = malloc(2 * len + 2)))
        fatal("out of memory");
    for (i = 0; i < len; i++) {
        out[2 * i] = w[i] & 0xff;
        out[2 * i + 1] = w[i] >> 8;
    }
    out[2 * len] = out[2 * len + 1] = 0;
    *n = 2 * len + 2;
    free(w);
    return out;
}

uint8_t *prog_cable(const uint8_t *d, size_t size, size_t *n)
{
    uint8_t *out;

    if (size >= 12 && !memcmp(d, magic, sizeof(magic)))
        return from_hp(d, size, n);
    if (size >= sizeof(binary_form)
        && !memcmp(d, binary_form, sizeof(binary_form))) {
        if (!(out = malloc(size)))
            fatal("out of memory");
        memcpy(out, d, size);
        *n = size;
        return out;
    }
    if (!size || (size == 2 && !d[0] && !d[1])) {
        /* no program, or the 00 00 a calculator sends for none */
        if (!(out = calloc(1, 2)))
            fatal("out of memory");
        *n = 2;
        return out;
    }
    return from_text(d, size, n);
}

char *prog_source(const uint8_t *d, size_t size, int cable, int *format)
{
    uint8_t *w;
    size_t n, bom;
    char *s;

    if (cable) {
        *format = PROG_CABLE;
        w = NULL;
        n = size;
    } else {
        if (size >= 12 && !memcmp(d, magic, sizeof(magic)))
            *format = PROG_HP;
        else
            *format = text_order(d, size, &bom) >= 0 ? PROG_UTF16
                                                     : PROG_UTF8;
        if (!(w = prog_cable(d, size, &n)))
            return NULL;
        d = w;
    }
    if (n >= sizeof(binary_form) && !memcmp(d, binary_form,
                                            sizeof(binary_form))) {
        /* several functions or resources: not one text */
        free(w);
        return NULL;
    }
    s = utf16le_to_utf8(d, (long)(wlen(d, n) / 2));
    free(w);
    return s;
}

uint8_t *prog_encode(const char *s, int format, size_t *n)
{
    uint16_t *w;
    uint8_t *out;
    size_t units, i;

    if (format == PROG_UTF8 || format == PROG_HP) {
        *n = strlen(s);
        if (!(out = malloc(*n + 1)))
            fatal("out of memory");
        memcpy(out, s, *n + 1);
        return out;
    }
    w = utf8_to_utf16le(s, &units);
    /* a BOM, except as the calculator sends it: then a final zero */
    *n = 2 * units + 2;
    if (!(out = malloc(*n)))
        fatal("out of memory");
    if (format == PROG_CABLE) {
        out[2 * units] = out[2 * units + 1] = 0;
    } else {
        out[0] = 0xff;
        out[1] = 0xfe;
    }
    for (i = 0; i < units; i++) {
        out[2 * i + (format != PROG_CABLE) * 2] = w[i] & 0xff;
        out[2 * i + 1 + (format != PROG_CABLE) * 2] = w[i] >> 8;
    }
    free(w);
    return out;
}
