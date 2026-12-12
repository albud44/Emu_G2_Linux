/*
 * usbprot.h - the link's framing on USB (USBPROT version 1), as the CK
 * does it (0xdfaf0 receives, 0xdb540 sends), without any I/O: the caller
 * feeds it the reports it reads and the time, and it writes reports
 * through a callback. See docs/CARTOGRAPHIE.md, "Le transport USB".
 *
 * Opening: the probe 00 fa; the calculator answers with its information
 * block (0x72 bytes, from byte 1 of its reports, frame 0, 1...); a
 * version above 0x2914 (at +0x4e) switches to version 1 with ff ec.
 *
 * Then each message goes as frames:
 *   01 id:u32le size:u32le data      the first one
 *   NN data                          the next ones, NN = 2..0xfd then 2
 * and the receiver answers with acknowledgements
 *   fe kind seq:u16le pos:u32le id:u32le
 * kind 1: received up to pos (every 76 frames, and at the end); kind 0:
 * frame seq missed, resend from it, at pos. The sender keeps at most 240
 * frames ahead of the last acknowledgement. The last acknowledgement sent
 * is repeated every 500 ms. Unlike the CK, a sender that waits 2 s for an
 * acknowledgement starts the message over: a receiver that missed the
 * first frame asks for a resend with the previous message's id, which the
 * sender leaves alone, and the CK's would wait forever.
 *
 * Closing: 00 fa again; the calculator answers with its information block
 * and goes quiet. A G2 that goes on repeating its acknowledgement to
 * nobody freezes (2026-10-22).
 */
#ifndef USBPROT_H
#define USBPROT_H

#include <stddef.h>
#include <stdint.h>

#define USBPROT_INFO 0x72

struct usbprot_ops {
    /* one report of rout bytes (the report id is the caller's) */
    void (*write)(void *ctx, const uint8_t *report, size_t n);
    /* the opening is done: the calculator's information block */
    void (*connected)(void *ctx, const uint8_t *info, size_t n);
    /* a whole message received */
    void (*message)(void *ctx, const uint8_t *m, size_t n);
    /* bytes done of a message of total bytes; in: received, else sent;
       what: its first byte (f7, fc...), -1 if empty */
    void (*progress)(void *ctx, int in, int what, int64_t done,
                     int64_t total);
};

struct usbprot_msg {
    struct usbprot_msg *next;
    size_t size;
    uint8_t data[];
};

enum { USBPROT_OPENING, USBPROT_V1, USBPROT_CLOSED, USBPROT_FAILED };

struct usbprot {
    const struct usbprot_ops *ops;
    void *ctx;
    size_t rin, rout;          /* report lengths, without report id */
    int state;
    uint8_t *report;           /* rout bytes to build frames in */
    /* opening */
    uint32_t open_deadline;
    uint8_t info[USBPROT_INFO];
    unsigned info_frame;
    /* receiving */
    uint8_t ack[12];           /* fe kind seq 00 pos id, as last sent */
    uint32_t ack_at;           /* when to repeat it; 0: never sent */
    int resend_asked;
    uint32_t rx_size, rx_pos, rx_next_ack;
    uint8_t *rx;
    uint32_t rx_progress_at;
    int rx_what;               /* its first byte, -1 if empty */
    /* sending */
    struct usbprot_msg *queue, **tail, *cur;
    uint32_t tx_id;
    size_t tx_pos, tx_window;
    uint8_t tx_seq;
    int peer_ack;              /* an acknowledgement came, not yet used */
    uint8_t peer_seq;          /* 0, or the frame it asks for again */
    uint32_t peer_pos, peer_id;
    uint32_t tx_progress_at;
    uint32_t tx_moved_at;      /* last frame sent or acknowledgement */
};

void usbprot_init(struct usbprot *p, size_t rin, size_t rout,
                  const struct usbprot_ops *ops, void *ctx);
void usbprot_free(struct usbprot *p);

/* Write the probe 00 fa; the opening must be done within 1 s. */
void usbprot_open(struct usbprot *p, uint32_t now);

/* A report read from the calculator (n bytes). */
void usbprot_input(struct usbprot *p, const uint8_t *r, size_t n,
                   uint32_t now);

/* Queue a message (malloc'ed; freed once sent, or by usbprot_free). */
void usbprot_queue(struct usbprot *p, struct usbprot_msg *m);

/* Do what is due: at most one frame of a message, the repeated
   acknowledgement, the opening's deadline. Returns how long nothing is
   due, in ms (0: call again now), or -1 once the link failed. */
int usbprot_step(struct usbprot *p, uint32_t now);

/* Write 00 fa, which ends the calculator's session; anything read after
   is left alone. */
void usbprot_close(struct usbprot *p);

#endif
