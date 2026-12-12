/*
 * util.c - files, UTF-16 text and the locale (util.h).
 */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"
#include "util.h"

int locale_french(void)
{
    static const char *const vars[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    size_t i;

    for (i = 0; i < sizeof(vars) / sizeof(*vars); i++) {
        const char *l = getenv(vars[i]);

        if (l && *l)
            return !strncmp(l, "fr", 2);
    }
    return 0;
}

uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = NULL;
    long n;

    if (f && !fseek(f, 0, SEEK_END) && (n = ftell(f)) >= 0
        && !fseek(f, 0, SEEK_SET) && (data = malloc(n ? n : 1))
        && fread(data, 1, n, f) != (size_t)n) {
        free(data);
        data = NULL;
    }
    if (data)
        *len = (size_t)n;
    if (f)
        fclose(f);
    return data;
}

int write_file(const char *path, const void *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    int ok;

    if (!f)
        return -1;
    ok = fwrite(data, 1, len, f) == len;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}

int make_path(const char *path)
{
    char *p = strdup(path), *s;
    int ret = 0;

    if (!p)
        fatal("out of memory");
    for (s = p + 1; ret == 0; s++) {
        if (*s != '/' && *s)
            continue;
        {
            char c = *s;

            *s = 0;
            if (mkdir(p, 0777) && errno != EEXIST)
                ret = -1;
            *s = c;
            if (!c)
                break;
        }
    }
    free(p);
    return ret;
}

int remove_tree(const char *path)
{
    struct stat st;

    if (lstat(path, &st))
        return errno == ENOENT ? 0 : -1;
    if (S_ISDIR(st.st_mode)) {
        empty_dir(path);
        return rmdir(path);
    }
    return unlink(path);
}

void empty_dir(const char *path)
{
    DIR *d = opendir(path);
    struct dirent *e;

    while (d && (e = readdir(d))) {
        char *sub;

        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (asprintf(&sub, "%s/%s", path, e->d_name) < 0)
            fatal("out of memory");
        if (remove_tree(sub))
            logmsg("cannot remove %s", sub);
        free(sub);
    }
    if (d)
        closedir(d);
}

/* Append code point c to s as UTF-8. */
size_t put_utf8(char *s, size_t n, uint32_t c)
{
    if (c < 0x80) {
        s[n++] = (char)c;
    } else if (c < 0x800) {
        s[n++] = (char)(0xc0 | c >> 6);
        s[n++] = (char)(0x80 | (c & 0x3f));
    } else if (c < 0x10000) {
        s[n++] = (char)(0xe0 | c >> 12);
        s[n++] = (char)(0x80 | (c >> 6 & 0x3f));
        s[n++] = (char)(0x80 | (c & 0x3f));
    } else {
        s[n++] = (char)(0xf0 | c >> 18);
        s[n++] = (char)(0x80 | (c >> 12 & 0x3f));
        s[n++] = (char)(0x80 | (c >> 6 & 0x3f));
        s[n++] = (char)(0x80 | (c & 0x3f));
    }
    return n;
}

char *utf16le_to_utf8(const void *s, long n)
{
    const uint8_t *b = s;
    long i, len = 0;
    size_t k = 0;
    char *out;

    if (n < 0)
        while (b[2 * len] || b[2 * len + 1])
            len++;
    else
        len = n;
    if (!(out = malloc((size_t)len * 3 + 1)))
        fatal("out of memory");
    for (i = 0; i < len; i++) {
        uint32_t c = b[2 * i] | b[2 * i + 1] << 8;

        if (c >= 0xd800 && c < 0xdc00 && i + 1 < len) {
            uint32_t d = b[2 * i + 2] | b[2 * i + 3] << 8;

            if (d >= 0xdc00 && d < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00);
                i++;
            }
        }
        k = put_utf8(out, k, c);
    }
    out[k] = 0;
    return out;
}

/* Append code point c to w as UTF-16. */
static size_t put_utf16(uint16_t *w, size_t n, uint32_t c)
{
    if (c < 0x10000) {
        w[n++] = (uint16_t)c;
    } else {
        c -= 0x10000;
        w[n++] = (uint16_t)(0xd800 | c >> 10);
        w[n++] = (uint16_t)(0xdc00 | (c & 0x3ff));
    }
    return n;
}

long utf8_strict_to_utf16(const uint8_t *s, size_t size, uint16_t *w)
{
    size_t i = 0, n = 0;

    while (i < size) {
        uint32_t c = s[i], min;
        int more, k;

        if (c < 0x80) {
            more = 0, min = 0;
        } else if ((c & 0xe0) == 0xc0) {
            more = 1, min = 0x80, c &= 0x1f;
        } else if ((c & 0xf0) == 0xe0) {
            more = 2, min = 0x800, c &= 0x0f;
        } else if ((c & 0xf8) == 0xf0) {
            more = 3, min = 0x10000, c &= 0x07;
        } else {
            return -1;
        }
        if (more && i + more >= size)
            return -1;
        for (k = 1; k <= more; k++) {
            if ((s[i + k] & 0xc0) != 0x80)
                return -1;
            c = c << 6 | (s[i + k] & 0x3f);
        }
        if (c < min || c > 0x10ffff || (c >= 0xd800 && c < 0xe000))
            return -1;
        n = put_utf16(w, n, c);
        i += more + 1;
    }
    return (long)n;
}

uint16_t *utf8_to_utf16le(const char *s, size_t *n)
{
    size_t size = strlen(s);
    uint16_t *w = malloc((size + 1) * sizeof(uint16_t));
    long m;
    size_t i;

    if (!w)
        fatal("out of memory");
    if ((m = utf8_strict_to_utf16((const uint8_t *)s, size, w)) < 0)
        for (i = 0, m = 0; i < size; i++)
            w[m++] = (uint8_t)s[i];
    w[m] = 0;
    *n = (size_t)m;
    return w;
}
