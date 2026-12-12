/*
 * objet.c - what a calculator sends with its Envoi key (objet.h).
 *
 * Before any session with the PC, a G2 sends in protocol 1, uncompressed,
 * with a CRC field that is not the one of protocol 3 (J3D: ab 00, with
 * every file intact, 2026-11-02): ck-linux's msg_object() would refuse it.
 * After a session that offered protocol 3 (a file dropped, ck-linux), the
 * same key sends it compressed, f7 03 (the virtual G2, 2026-12-10). The
 * zlib stream has its own checksum; an uncompressed message has only its
 * sizes to check.
 */
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "objet.h"
#include "util.h"

#define MAX_OBJECT (64u << 20)

char *objet_nom(const uint8_t *m, size_t n, int *kind)
{
    const uint8_t *p = m + 6;   /* the payload: kind, name size, CRC, name */
    uint8_t *buf = NULL;
    size_t size;
    char *name = NULL;

    if (n < 10 || m[0] != 0xf7)
        return NULL;
    size = (size_t)m[2] << 24 | m[3] << 16 | m[4] << 8 | m[5];
    if (size != n - 6)
        return NULL;
    if (m[1] >= 2 && size > 7 && m[10] == 0x78 && m[11] == 0x01) {
        uLongf want = (uLongf)m[6] | (uLongf)m[7] << 8 | (uLongf)m[8] << 16
                      | (uLongf)m[9] << 24, got = want;

        if (want < 4 || want > MAX_OBJECT || !(buf = malloc(want)))
            return NULL;
        if (uncompress(buf, &got, m + 10, size - 4) != Z_OK || got != want) {
            free(buf);
            return NULL;
        }
        p = buf;
        size = want;
    }
    if (4u + p[1] <= size) {
        *kind = p[0];
        name = utf16le_to_utf8(p + 4, p[1] / 2);
    }
    free(buf);
    return name;
}

int objet_permis(int kind)
{
    return kind >= 2 && kind <= 6;
}
