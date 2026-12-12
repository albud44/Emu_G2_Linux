/*
 * msg.c - the link's messages (msg.h).
 */
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "msg.h"
#include "log.h"

uint16_t msg_crc16_more(uint16_t c, const uint8_t *d, size_t n)
{
    int k;

    while (n--) {
        c ^= (uint16_t)(*d++ << 8);
        for (k = 0; k < 8; k++)
            c = c & 0x8000 ? (uint16_t)(c << 1 ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}

uint16_t msg_crc16(const uint8_t *d, size_t n)
{
    return msg_crc16_more(0, d, n);
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

/* 0x1e6160: when it gains, bytes 6 on become the payload's size (LE32)
   then its zlib stream. A receiver knows the stream by its first two
   bytes, 78 01 (0x1eabf0): zlib writes them at level 1 only. The CK's
   own deflate gives other bytes than zlib (measured on 86 messages,
   2026-10-29); the calculator only inflates them. */
static size_t compress_payload(uint8_t **msg, size_t total)
{
    uint8_t *m = *msg, *out;
    uLongf zn;
    size_t size = total - 6;

    if (m[1] < 2 || size <= 0x7f)
        return total;
    zn = compressBound(size);
    if (!(out = malloc(10 + zn)))
        fatal("out of memory");
    if (compress2(out + 10, &zn, m + 6, size, 1) != Z_OK
        || zn + 4 >= size) {
        free(out);
        return total;
    }
    memcpy(out, m, 6);
    out[6] = size;
    out[7] = size >> 8;
    out[8] = size >> 16;
    out[9] = size >> 24;
    put_be32(out + 2, (uint32_t)zn + 4);
    free(m);
    *msg = out;
    return 10 + zn;
}

/* 0x1e8f50 (kind, name, then size bytes of data), given its type, then
   its CRC (0x1ee980) and its compression (0x1e6160). */
static uint8_t *named(int type, int kind, const uint16_t *name, size_t len,
                      const uint8_t *data, size_t size, int protocol,
                      size_t *n)
{
    size_t total, i;
    uint8_t *m;
    uint16_t crc;

    if (len > 127)
        len = 127;
    total = 10 + 2 * len + size;
    if (!(m = malloc(total)))
        fatal("out of memory");
    m[0] = (uint8_t)type;
    m[1] = (uint8_t)protocol;
    put_be32(m + 2, (uint32_t)(total - 6));
    m[6] = (uint8_t)kind;
    m[7] = (uint8_t)(2 * len);
    m[8] = m[9] = 0;
    for (i = 0; i < len; i++) {
        uint16_t c;

        memcpy(&c, name + i, 2);
        m[10 + 2 * i] = c & 0xff;
        m[11 + 2 * i] = c >> 8;
    }
    if (size)
        memcpy(m + 10 + 2 * len, data, size);
    crc = msg_crc16(m, total);
    m[8] = crc & 0xff;
    m[9] = crc >> 8;
    *n = compress_payload(&m, total);
    return m;
}

uint8_t *msg_file(int kind, const uint16_t *name, size_t len,
                  const uint8_t *data, size_t size, int protocol, size_t *n)
{
    return named(0xf7, kind, name, len, data, size, protocol, n);
}

uint8_t *msg_delete(int kind, const uint16_t *name, size_t len,
                    int protocol, size_t *n)
{
    return named(0xeb, kind, name, len, NULL, 0, protocol, n);
}

int msg_object(const uint8_t *m, size_t n, struct msg_object *o)
{
    uint8_t *buf = NULL, *c;
    uint32_t size;
    uint16_t crc;

    memset(o, 0, sizeof(*o));
    if (n < 10 || m[0] != 0xf7 || (size = be32(m + 2)) + 6 > n)
        return -1;
    if (size > 7 && m[10] == 0x78 && m[11] == 0x01) {
        uLongf want = (uLongf)m[6] | (uLongf)m[7] << 8 | (uLongf)m[8] << 16
                      | (uLongf)m[9] << 24;

        if (want < 4 || want > (64u << 20) || !(buf = malloc(6 + want))
            || uncompress(buf + 6, &want, m + 10, size - 4) != Z_OK) {
            free(buf);
            logmsg("damaged compressed message, dropped");
            return -1;
        }
        memcpy(buf, m, 2);
        put_be32(buf + 2, (uint32_t)want);
        m = buf;
        size = (uint32_t)want;
    }
    if (size < 4 || 4u + m[7] > size) {
        free(buf);
        return -1;
    }
    /* the CRC is over the whole message with its own field at zero */
    if (!(c = malloc(6 + size)))
        fatal("out of memory");
    memcpy(c, m, 6 + size);
    c[8] = c[9] = 0;
    crc = msg_crc16(c, 6 + size);
    free(c);
    if (crc != (uint16_t)(m[8] | m[9] << 8)) {
        free(buf);
        logmsg("CRC mismatch, message dropped");
        return -1;
    }
    o->kind = m[6];
    o->name = (const uint16_t *)(m + 10);
    o->len = m[7] / 2u;
    o->data = m + 10 + m[7];
    o->size = size - 4 - m[7];
    o->buf = buf;
    return 0;
}

void msg_protocol(uint8_t m[7])
{
    static const uint8_t fd[7] = { 0xfd, 1, 0, 0, 0, 1, MSG_PROTOCOL };

    memcpy(m, fd, sizeof(fd));
}

void msg_restore(int start, int protocol, uint8_t m[11])
{
    static const uint8_t e8[11] = { 0xe8, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0 };

    memcpy(m, e8, sizeof(e8));
    m[1] = (uint8_t)protocol;
    m[10] = start ? 1 : 0;
}
