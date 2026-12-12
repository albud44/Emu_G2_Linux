/*
 * usbprot.c - the link's framing on USB (usbprot.h).
 */
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "usbprot.h"

/* the information block's version from which the CK switches to version
   1 (0xdfaf0, with its setting debugUsbProtType at 1) */
#define MIN_VERSION 0x2914
#define OPEN_MS 1000
#define ACK_REPEAT_MS 500
#define PROGRESS_MS 100
#define RESTART_MS 2000

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

/* the frame after seq: 2..0xfd, then 2 again */
static uint8_t next_seq(uint8_t seq)
{
    return seq == 0xfd ? 2 : seq + 1;
}

/* What the receiver acknowledges at once: 76 frames (0xdfaf0). */
static uint32_t ack_span(const struct usbprot *p)
{
    return (uint32_t)(p->rin * 76 - 76);
}

/* What the sender sends ahead of an acknowledgement: 240 frames
   (0xdb540). */
static size_t window_span(const struct usbprot *p)
{
    return p->rout * 240 - 240;
}

static void write_report(struct usbprot *p, const uint8_t *d, size_t n)
{
    memset(p->report, 0, p->rout);
    memcpy(p->report, d, n < p->rout ? n : p->rout);
    p->ops->write(p->ctx, p->report, p->rout);
}

void usbprot_init(struct usbprot *p, size_t rin, size_t rout,
                  const struct usbprot_ops *ops, void *ctx)
{
    memset(p, 0, sizeof(*p));
    p->ops = ops;
    p->ctx = ctx;
    p->rin = rin;
    p->rout = rout;
    p->tail = &p->queue;
    p->ack[2] = 0xff;
    if (!(p->report = malloc(rout)))
        fatal("out of memory");
}

void usbprot_free(struct usbprot *p)
{
    struct usbprot_msg *m, *next;

    free(p->cur);
    for (m = p->queue; m; m = next) {
        next = m->next;
        free(m);
    }
    free(p->rx);
    free(p->report);
    p->queue = p->cur = NULL;
    p->rx = p->report = NULL;
}

void usbprot_open(struct usbprot *p, uint32_t now)
{
    static const uint8_t probe[2] = { 0x00, 0xfa };

    p->state = USBPROT_OPENING;
    p->info_frame = 0;
    p->open_deadline = now + OPEN_MS;
    write_report(p, probe, sizeof(probe));
}

void usbprot_close(struct usbprot *p)
{
    static const uint8_t probe[2] = { 0x00, 0xfa };

    if (p->state == USBPROT_V1 || p->state == USBPROT_OPENING)
        write_report(p, probe, sizeof(probe));
    p->state = USBPROT_CLOSED;
}

void usbprot_queue(struct usbprot *p, struct usbprot_msg *m)
{
    m->next = NULL;
    *p->tail = m;
    p->tail = &m->next;
}

/* ---- opening ------------------------------------------------------------- */

static void opening_input(struct usbprot *p, const uint8_t *r, size_t n)
{
    size_t chunk = n - 1, at, len;
    static const uint8_t v1[8] = { 0xff, 0xec };

    /* before the answer, what a calculator still sends of a session left
       open (its repeated acknowledgement) is left alone; the CK gives up
       there and opens the link again */
    if (!p->info_frame && r[0] != 0)
        return;
    if (r[0] != p->info_frame) {
        logmsg("link: out of sync while opening (frame %u, want %u)",
               r[0], p->info_frame);
        p->state = USBPROT_FAILED;
        return;
    }
    at = r[0] * chunk;
    len = USBPROT_INFO - at < chunk ? USBPROT_INFO - at : chunk;
    memcpy(p->info + at, r + 1, len);
    p->info_frame++;
    if (at + len < USBPROT_INFO)
        return;
    if (le32(p->info + 0x4e) <= MIN_VERSION) {
        /* the CK would go on in its first protocol: not done */
        logmsg("link: a calculator of version %u, too old for ck-linux",
               le32(p->info + 0x4e));
        p->state = USBPROT_FAILED;
        return;
    }
    write_report(p, v1, sizeof(v1));
    p->state = USBPROT_V1;
    if (log_verbose)
        logmsg("link: version 1 (calculator version %u)",
               le32(p->info + 0x4e));
    p->ops->connected(p->ctx, p->info, USBPROT_INFO);
}

/* ---- receiving ----------------------------------------------------------- */

static void send_ack(struct usbprot *p, int kind, uint32_t now)
{
    p->ack[0] = 0xfe;
    p->ack[1] = (uint8_t)kind;
    p->ack[3] = 0;
    write_report(p, p->ack, sizeof(p->ack));
    p->ack_at = now + ACK_REPEAT_MS;
}

/* An acknowledgement of a message being sent (0xdfaf0, for 0xdb540). */
static void peer_ack(struct usbprot *p, const uint8_t *r)
{
    if (r[1] != 0 && r[1] != 1) {
        logmsg("link: unknown acknowledgement %02x", r[1]);
        return;
    }
    p->peer_pos = le32(r + 4);
    p->peer_id = le32(r + 8);
    p->peer_seq = r[1] == 0 ? r[2] : 0;
    p->peer_ack = 1;
    if (log_verbose > 1)
        logmsg("link: acknowledged kind %d frame %d pos %u id %u", r[1],
               r[2], p->peer_pos, p->peer_id);
}

static void data_input(struct usbprot *p, const uint8_t *r, size_t n,
                       uint32_t now)
{
    size_t head = r[0] == 1 ? 9 : 1, len, room;

    if (r[0] == 1) {
        /* a new message (another one cut short is dropped) */
        uint32_t size = le32(r + 5);

        free(p->rx);
        if (!(p->rx = malloc(size ? size : 1)))
            fatal("out of memory");
        p->rx_size = size;
        p->rx_pos = 0;
        p->rx_next_ack = ack_span(p);
        p->rx_progress_at = 0;
        p->rx_what = size && n > head ? r[head] : -1;
        p->ack[2] = 1;
        put_le32(p->ack + 4, 0);
        put_le32(p->ack + 8, le32(r + 1));
        p->resend_asked = 0;
    }
    if (r[0] != p->ack[2]) {
        /* missed frames: ask once for a resend from the one wanted */
        if (!p->resend_asked) {
            if (log_verbose)
                logmsg("link: frame %d, want %d: resend from %u", r[0],
                       p->ack[2], p->rx_pos);
            send_ack(p, 0, now);
            p->resend_asked = 1;
        }
        return;
    }
    /* the position counts whole frames, past the end of the message for
       the last one, as the CK's does (an acknowledgement of a message of
       1033 bytes in two frames says 2038, 2026-10-22) */
    len = n - head;
    room = p->rx_size - p->rx_pos;
    memcpy(p->rx + p->rx_pos, r + head, len < room ? len : room);
    p->rx_pos += (uint32_t)len;
    p->resend_asked = 0;
    put_le32(p->ack + 4, p->rx_pos);
    if (p->rx_pos < p->rx_size) {
        p->ack[2] = next_seq(p->ack[2]);
        if (p->rx_pos > p->rx_next_ack) {
            send_ack(p, 1, now);
            p->rx_next_ack = p->rx_pos + ack_span(p);
        }
        if (p->ops->progress && now - p->rx_progress_at >= PROGRESS_MS) {
            p->rx_progress_at = now;
            p->ops->progress(p->ctx, 1, p->rx_what, p->rx_pos,
                             p->rx_size);
        }
        return;
    }
    /* complete */
    send_ack(p, 1, now);
    p->ack[2] = 0xff;
    if (p->ops->progress)
        p->ops->progress(p->ctx, 1, p->rx_what, p->rx_size, p->rx_size);
    {
        uint8_t *m = p->rx;
        uint32_t size = p->rx_size;

        p->rx = NULL;
        p->rx_size = p->rx_pos = 0;
        p->ops->message(p->ctx, m, size);
        free(m);
    }
}

void usbprot_input(struct usbprot *p, const uint8_t *r, size_t n,
                   uint32_t now)
{
    if (n < 12 || n > p->rin) {
        logmsg("link: report of %zu bytes left out", n);
        return;
    }
    if (log_verbose > 1)
        logmsg("link: < %02x %02x %02x %02x %02x %02x %02x %02x %02x", r[0],
               r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8]);
    switch (p->state) {
    case USBPROT_OPENING:
        opening_input(p, r, n);
        return;
    case USBPROT_V1:
        break;
    default:
        return;
    }
    switch (r[0]) {
    case 0x00:
        /* the calculator opens its link again: start over */
        logmsg("link: the calculator restarted the link");
        p->state = USBPROT_FAILED;
        return;
    case 0xff:
        if (r[7] != 0) {
            logmsg("link: the calculator asks for version %d of the "
                   "framing, not done", r[7] + 1);
            p->state = USBPROT_FAILED;
        }
        return;
    case 0xfe:
        peer_ack(p, r);
        return;
    default:
        data_input(p, r, n, now);
    }
}

/* ---- sending ------------------------------------------------------------- */

/* The first byte of the message being sent, -1 if empty. */
static int tx_what(const struct usbprot *p)
{
    return p->cur->size ? p->cur->data[0] : -1;
}

static void message_sent(struct usbprot *p)
{
    if (p->ops->progress)
        p->ops->progress(p->ctx, 0, tx_what(p), (int64_t)p->cur->size,
                         (int64_t)p->cur->size);
    if (log_verbose > 1)
        logmsg("link: message %u sent", p->tx_id);
    free(p->cur);
    p->cur = NULL;
}

/* One frame of the message being sent. */
static void send_frame(struct usbprot *p, uint32_t now)
{
    size_t head = 1, len;

    p->report[0] = p->tx_seq;
    if (p->tx_seq == 1) {
        put_le32(p->report + 1, p->tx_id);
        put_le32(p->report + 5, (uint32_t)p->cur->size);
        head = 9;
    }
    len = p->rout - head;
    if (len > p->cur->size - p->tx_pos)
        len = p->cur->size - p->tx_pos;
    memset(p->report + head, 0, p->rout - head);
    memcpy(p->report + head, p->cur->data + p->tx_pos, len);
    p->ops->write(p->ctx, p->report, p->rout);
    p->tx_pos += len;
    p->tx_seq = next_seq(p->tx_seq);
    p->tx_moved_at = now;
    if (p->ops->progress && now - p->tx_progress_at >= PROGRESS_MS) {
        p->tx_progress_at = now;
        p->ops->progress(p->ctx, 0, tx_what(p), (int64_t)p->tx_pos,
                         (int64_t)p->cur->size);
    }
}

int usbprot_step(struct usbprot *p, uint32_t now)
{
    int wait = ACK_REPEAT_MS;

    if (p->state == USBPROT_FAILED)
        return -1;
    if (p->state == USBPROT_CLOSED)
        return ACK_REPEAT_MS;
    if (p->state == USBPROT_OPENING) {
        if ((int32_t)(now - p->open_deadline) >= 0) {
            logmsg("link: the calculator did not answer the probe");
            p->state = USBPROT_FAILED;
            return -1;
        }
        return (int)(p->open_deadline - now);
    }
    /* the last acknowledgement, again (0xdb540, timer at +0xa0) */
    if (p->ack_at && (int32_t)(now - p->ack_at) >= 0) {
        write_report(p, p->ack, sizeof(p->ack));
        p->ack_at = now + ACK_REPEAT_MS;
    }
    if (p->ack_at)
        wait = (int)(p->ack_at - now);
    if (!p->cur && p->queue) {
        p->cur = p->queue;
        if (!(p->queue = p->cur->next))
            p->tail = &p->queue;
        p->tx_id++;
        p->tx_pos = 0;
        p->tx_seq = 1;
        p->tx_window = window_span(p);
        p->tx_progress_at = p->tx_moved_at = now;
    }
    if (!p->cur)
        return wait;
    if (p->peer_ack) {
        p->peer_ack = 0;
        if (p->peer_id == p->tx_id) {
            p->tx_moved_at = now;
            p->tx_window = p->peer_pos + window_span(p);
            if (p->peer_seq) {
                if (log_verbose)
                    logmsg("link: resend from frame %d, pos %u",
                           p->peer_seq, p->peer_pos);
                p->tx_pos = p->peer_pos;
                p->tx_seq = p->peer_seq;
            }
            if (p->tx_pos >= p->cur->size) {
                message_sent(p);
                return 0;
            }
        } else if (log_verbose) {
            logmsg("link: acknowledgement of message %u, sending %u",
                   p->peer_id, p->tx_id);
        }
    }
    if (p->tx_pos < p->tx_window && p->tx_pos < p->cur->size) {
        send_frame(p, now);
        return 0;
    }
    /* waiting for an acknowledgement */
    if ((int32_t)(now - p->tx_moved_at) >= RESTART_MS) {
        logmsg("link: no acknowledgement of message %u, sent again",
               p->tx_id);
        p->tx_pos = 0;
        p->tx_seq = 1;
        p->tx_window = window_span(p);
        p->tx_moved_at = now;
        return 0;
    }
    if ((int)(p->tx_moved_at + RESTART_MS - now) < wait)
        wait = (int)(p->tx_moved_at + RESTART_MS - now);
    return wait;
}
