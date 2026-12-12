/*
 * msg.h - the link's messages, as the CK builds and reads them: a 6-byte
 * header (type, the sender's protocol, payload size BE32), then the
 * payload. See docs/CARTOGRAPHIE.md, "Format d'un message".
 */
#ifndef MSG_H
#define MSG_H

#include <stddef.h>
#include <stdint.h>

/* The protocol ck-linux offers a calculator (0xfd), as the CK does. */
#define MSG_PROTOCOL 3

/* CRC-16/XMODEM (polynomial 0x1021, initial 0, no reflection), the CRC
   of every message (0x1ee980, 0x1efc70). */
uint16_t msg_crc16(const uint8_t *d, size_t n);
/* The same, going on from crc (0x1efcb0). */
uint16_t msg_crc16_more(uint16_t crc, const uint8_t *d, size_t n);

/* A file message (0xf7) of kind, named name (UTF-16, len units; 127 at
   most are kept), carrying size bytes of data, for a calculator speaking
   protocol, as 0x1e8f50 then 0x1ee980 and 0x1e6160 build it: CRC over
   the whole message, then compressed when protocol >= 2, the payload is
   over 0x7f bytes and it gains. Malloc'ed, *n bytes. */
uint8_t *msg_file(int kind, const uint16_t *name, size_t len,
                  const uint8_t *data, size_t size, int protocol, size_t *n);

/* eb: the object of kind named name (UTF-16, len units) deleted on the
   calculator, as 0x589f0 builds it: a file message without data, of type
   eb. Kinds: 2 application, 3 list, 4 matrix, 5 note, 6 program, 0x0b
   exam mode; 0x13 a file of an application, named "<app>.hpappdir/<file>"
   (0x3b910). The CK renames an object by sending it under its new name,
   then this message for the old one (0x40af0, 0x410f0). Malloc'ed, *n
   bytes. */
uint8_t *msg_delete(int kind, const uint16_t *name, size_t len,
                    int protocol, size_t *n);

/* A file message received, read as 0x57e50 does. */
struct msg_object {
    int kind;
    const uint16_t *name;   /* not NUL-terminated, len units, unaligned */
    size_t len;
    const uint8_t *data;
    size_t size;
    uint8_t *buf;           /* the message decompressed, if it was: free() */
};

/* Decompress m if needed (0x1eabf0, 0x1e62f0), check its CRC and read
   its kind, name and data. 0, or -1 if it is not a file message or is
   damaged. */
int msg_object(const uint8_t *m, size_t n, struct msg_object *o);

/* fd: the protocol message the CK sends a calculator that connects
   (0x59390): fd, 1 (the CK's virtual calculator, seen on the wire),
   size 1, then MSG_PROTOCOL. */
void msg_protocol(uint8_t m[7]);

/* e8 01 (start) or e8 00 (end) of a restore (0x58f90): a file message of
   kind 0 without name and one byte of data, without CRC. A calculator
   empties its storage on e8 01 and restarts from it on e8 00. 02 and 03
   (firmware update) are never built. m: 11 bytes. */
void msg_restore(int start, int protocol, uint8_t m[11]);

#endif
