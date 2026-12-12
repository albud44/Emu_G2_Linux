/*
 * zip.c - the zip files of the CK's backups, with zlib alone.
 *
 * Written as QuaZip writes them for the CK (0xa8c50, measured on a backup
 * of HP's CK, 2026-10-22): deflated at zlib's default level, bit
 * 3 set and a data descriptor after each file (the local header holds the
 * CRC and sizes as well), "made by" Unix 3.0, attributes 0100666, no extra
 * field, names in Windows-1250 without the UTF-8 flag.
 */
#include <dirent.h>
#include <errno.h>
#include <iconv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <zlib.h>

#include "log.h"
#include "util.h"
#include "zip.h"

/* Every file of a folder: its name in the zip (Windows-1250) and its
   local path. */
struct entry {
    char *name;
    char *path;
    uint32_t crc, csize, usize, offset;
    uint16_t time, date;
};

struct list {
    struct entry *e;
    size_t n;
};

/* s converted from one charset to another, malloc'ed; a character the
   target lacks becomes '?', as QTextCodec does. */
static char *convert(const char *to, const char *from, const char *s,
                     size_t len)
{
    iconv_t cd = iconv_open(to, from);
    size_t room = 4 * len + 1, left = room - 1;
    char *out = malloc(room), *in = (char *)s, *o = out;

    if (cd == (iconv_t)-1 || !out)
        fatal("cannot convert %s to %s", from, to);
    while (len && iconv(cd, &in, &len, &o, &left) == (size_t)-1) {
        if (errno != EILSEQ && errno != EINVAL)
            break;
        /* skip the character: one byte, or a whole UTF-8 sequence */
        do
            in++, len--;
        while (len && !strcmp(from, "UTF-8") && (*in & 0xc0) == 0x80);
        *o++ = '?';
        left--;
    }
    *o = 0;
    iconv_close(cd);
    return out;
}

int qdir_order(const struct dirent **a, const struct dirent **b)
{
    int r = strcasecmp((*a)->d_name, (*b)->d_name);

    return r ? r : strcmp((*a)->d_name, (*b)->d_name);
}

int qdir_visible(const struct dirent *e)
{
    return e->d_name[0] != '.';
}

/* The files under dir, each folder in turn where it sorts (0xab270). */
static void list_files(struct list *l, const char *root, const char *rel)
{
    struct dirent **names;
    char *dir;
    int n, i;

    if (asprintf(&dir, "%s%s%s", root, *rel ? "/" : "", rel) < 0)
        fatal("out of memory");
    n = scandir(dir, &names, qdir_visible, qdir_order);
    for (i = 0; i < n; i++) {
        char *path, *sub;
        struct stat st;

        if (asprintf(&path, "%s/%s", dir, names[i]->d_name) < 0
            || asprintf(&sub, "%s%s%s", rel, *rel ? "/" : "",
                        names[i]->d_name) < 0)
            fatal("out of memory");
        if (stat(path, &st)) {
            logmsg("cannot read %s, left out", path);
        } else if (S_ISDIR(st.st_mode)) {
            list_files(l, root, sub);
        } else if (S_ISREG(st.st_mode)) {
            struct entry *e;

            if (!(l->e = realloc(l->e, (l->n + 1) * sizeof(*l->e))))
                fatal("out of memory");
            e = &l->e[l->n++];
            memset(e, 0, sizeof(*e));
            e->name = convert("CP1250", "UTF-8", sub, strlen(sub));
            e->path = path;
            path = NULL;
            {
                /* MS-DOS time, local, as QDateTime gives it */
                struct tm tm;
                time_t t = st.st_mtime;

                localtime_r(&t, &tm);
                e->time = (uint16_t)(tm.tm_hour << 11 | tm.tm_min << 5
                                     | tm.tm_sec / 2);
                e->date = (uint16_t)((tm.tm_year - 80) << 9
                                     | (tm.tm_mon + 1) << 5 | tm.tm_mday);
            }
        }
        free(path);
        free(sub);
        free(names[i]);
    }
    if (n >= 0)
        free(names);
    free(dir);
}

static void put16(uint8_t *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v & 0xffff);
    put16(p + 2, v >> 16);
}

static unsigned get16(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | (uint32_t)get16(p + 2) << 16;
}

/* data deflated raw (window bits -15), as QuaZipFile::open with level
   -1; malloc'ed, *n bytes. */
static uint8_t *deflate_raw(const uint8_t *data, size_t size, size_t *n)
{
    z_stream z;
    uLong room;
    uint8_t *out;

    memset(&z, 0, sizeof(z));
    if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK)
        fatal("deflateInit2 failed");
    room = deflateBound(&z, size);
    if (!(out = malloc(room ? room : 1)))
        fatal("out of memory");
    z.next_in = (Bytef *)data;
    z.avail_in = (uInt)size;
    z.next_out = out;
    z.avail_out = (uInt)room;
    if (deflate(&z, Z_FINISH) != Z_STREAM_END)
        fatal("deflate failed");
    *n = z.total_out;
    deflateEnd(&z);
    return out;
}

static uint8_t *read_all(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = NULL;
    long n;

    if (f && !fseek(f, 0, SEEK_END) && (n = ftell(f)) >= 0
        && !fseek(f, 0, SEEK_SET) && (data = malloc(n ? n : 1))) {
        if (fread(data, 1, n, f) == (size_t)n) {
            *len = (size_t)n;
        } else {
            free(data);
            data = NULL;
        }
    }
    if (f)
        fclose(f);
    return data;
}

int zip_write_dir(const char *path, const char *dir)
{
    struct list l = { NULL, 0 };
    FILE *f = fopen(path, "wb");
    uint32_t pos = 0, cd_size = 0;
    uint8_t h[46];
    size_t i;
    int ok = f != NULL;

    if (!f)
        logmsg("cannot create %s", path);
    list_files(&l, dir, "");
    for (i = 0; ok && i < l.n; i++) {
        struct entry *e = &l.e[i];
        size_t size, csize, nlen = strlen(e->name);
        uint8_t *data = read_all(e->path, &size), *z;

        if (!data) {
            logmsg("cannot read %s", e->path);
            ok = 0;
            break;
        }
        z = deflate_raw(data, size, &csize);
        e->crc = (uint32_t)crc32(0, data, (uInt)size);
        e->csize = (uint32_t)csize;
        e->usize = (uint32_t)size;
        e->offset = pos;
        put32(h, 0x04034b50);
        put16(h + 4, 20);
        put16(h + 6, 8);
        put16(h + 8, Z_DEFLATED);
        put16(h + 10, e->time);
        put16(h + 12, e->date);
        put32(h + 14, e->crc);
        put32(h + 18, e->csize);
        put32(h + 22, e->usize);
        put16(h + 26, nlen);
        put16(h + 28, 0);
        ok = fwrite(h, 1, 30, f) == 30 && fwrite(e->name, 1, nlen, f) == nlen
            && fwrite(z, 1, csize, f) == csize;
        put32(h, 0x08074b50);
        put32(h + 4, e->crc);
        put32(h + 8, e->csize);
        put32(h + 12, e->usize);
        ok = ok && fwrite(h, 1, 16, f) == 16;
        pos += 30 + nlen + csize + 16;
        free(z);
        free(data);
    }
    for (i = 0; ok && i < l.n; i++) {
        struct entry *e = &l.e[i];
        size_t nlen = strlen(e->name);

        put32(h, 0x02014b50);
        put16(h + 4, 0x031e);
        put16(h + 6, 20);
        put16(h + 8, 8);
        put16(h + 10, Z_DEFLATED);
        put16(h + 12, e->time);
        put16(h + 14, e->date);
        put32(h + 16, e->crc);
        put32(h + 20, e->csize);
        put32(h + 24, e->usize);
        put16(h + 28, nlen);
        put16(h + 30, 0);
        put16(h + 32, 0);
        put16(h + 34, 0);
        put16(h + 36, 0);
        put32(h + 38, 0100666u << 16);
        put32(h + 42, e->offset);
        ok = fwrite(h, 1, 46, f) == 46 && fwrite(e->name, 1, nlen, f) == nlen;
        cd_size += 46 + nlen;
    }
    if (ok) {
        put32(h, 0x06054b50);
        put16(h + 4, 0);
        put16(h + 6, 0);
        put16(h + 8, l.n);
        put16(h + 10, l.n);
        put32(h + 12, cd_size);
        put32(h + 16, pos);
        put16(h + 20, 0);
        ok = fwrite(h, 1, 22, f) == 22;
    }
    if (f && fclose(f))
        ok = 0;
    if (!ok && f)
        remove(path);
    for (i = 0; i < l.n; i++) {
        free(l.e[i].name);
        free(l.e[i].path);
    }
    free(l.e);
    return ok ? (int)l.n : -1;
}

/* A name from the zip that stays inside the folder: not absolute, no
   ".." part. */
static int safe_name(const char *name)
{
    const char *p = name;

    if (*name == '/' || !*name)
        return 0;
    while (p) {
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || !p[2]))
            return 0;
        if ((p = strchr(p, '/')))
            p++;
    }
    return 1;
}

static uint8_t *inflate_raw(const uint8_t *data, size_t csize, size_t usize)
{
    uint8_t *out = malloc(usize ? usize : 1);
    z_stream z;
    int r;

    if (!out)
        fatal("out of memory");
    memset(&z, 0, sizeof(z));
    if (inflateInit2(&z, -15) != Z_OK)
        fatal("inflateInit2 failed");
    z.next_in = (Bytef *)data;
    z.avail_in = (uInt)csize;
    z.next_out = out;
    z.avail_out = (uInt)usize;
    r = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    if (r != Z_STREAM_END || z.total_out != usize) {
        free(out);
        return NULL;
    }
    return out;
}

int zip_extract(const char *path, const char *dir)
{
    size_t size, cd, end, i, count = 0;
    uint8_t *zip = read_all(path, &size);
    unsigned n;
    int ok = 1;

    if (!zip) {
        logmsg("cannot read %s", path);
        return -1;
    }
    /* the end of central directory record, before a comment */
    for (end = size >= 22 ? size - 22 : 0; end > 0 && get32(zip + end)
         != 0x06054b50; end--)
        ;
    if (size < 22 || get32(zip + end) != 0x06054b50) {
        logmsg("%s: not a zip file", path);
        free(zip);
        return -1;
    }
    n = get16(zip + end + 10);
    cd = get32(zip + end + 16);
    for (i = 0; ok && i < n; i++) {
        const uint8_t *c = zip + cd, *local, *data;
        unsigned method, nlen;
        uint32_t crc, csize, usize, off;
        char *name, *file;
        uint8_t *bytes;

        if (cd + 46 > end || get32(c) != 0x02014b50) {
            logmsg("%s: damaged central directory", path);
            ok = 0;
            break;
        }
        method = get16(c + 10);
        crc = get32(c + 16);
        csize = get32(c + 20);
        usize = get32(c + 24);
        nlen = get16(c + 28);
        off = get32(c + 42);
        name = convert("UTF-8", "CP1250", (const char *)c + 46, nlen);
        cd += 46 + nlen + get16(c + 30) + get16(c + 32);
        local = zip + off;
        if (off + 30 > size || get32(local) != 0x04034b50
            || (size_t)(local - zip) + 30 + get16(local + 26)
               + get16(local + 28) + csize > size) {
            logmsg("%s: %s: damaged entry", path, name);
            ok = 0;
        } else if (!safe_name(name)) {
            logmsg("%s: %s: name outside the folder, refused", path, name);
            ok = 0;
        } else if (name[nlen - 1] == '/') {
            /* a folder of its own */
            if (asprintf(&file, "%s/%s", dir, name) < 0)
                fatal("out of memory");
            make_path(file);
            free(file);
        } else {
            data = local + 30 + get16(local + 26) + get16(local + 28);
            bytes = method == 0 && csize == usize ? malloc(usize ? usize : 1)
                : method == Z_DEFLATED ? inflate_raw(data, csize, usize)
                : NULL;
            if (bytes && method == 0)
                memcpy(bytes, data, usize);
            if (!bytes || (uint32_t)crc32(0, bytes, usize) != crc) {
                logmsg("%s: %s: cannot unpack", path, name);
                ok = 0;
            } else {
                FILE *f;
                char *slash;

                if (asprintf(&file, "%s/%s", dir, name) < 0)
                    fatal("out of memory");
                slash = strrchr(file, '/');
                *slash = 0;
                make_path(file);
                *slash = '/';
                f = fopen(file, "wb");
                if (!f || fwrite(bytes, 1, usize, f) != usize || fclose(f)) {
                    logmsg("cannot write %s", file);
                    ok = 0;
                } else {
                    count++;
                }
                free(file);
            }
            free(bytes);
        }
        free(name);
    }
    free(zip);
    return ok ? (int)count : -1;
}
