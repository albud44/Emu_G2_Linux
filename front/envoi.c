/*
 * envoi.c - prime-arm-envoi FILE...: send files to the virtual G2, as
 * ck-linux sends them (the files dropped on the window, front.c).
 *
 * The link is ck-linux's own code, built from its copy in ck-linux/
 * sources (front/Makefile): the USB framing (usbprot.c), the messages
 * (msg.c), a local file as the message the CK sends (store.c, prog.c).
 * The calculator is the hidraw of a G2 on dummy_hcd only, the device the
 * USB bridge (scripts/pont-usb.py) plugs: a real G2 is never written to,
 * but by --message-g2.
 * A file dropped while the calculator starts waits for it to be plugged
 * and to answer (PLUG_MS).
 *
 * As the CK on connection: the protocol message (fd), then the files;
 * the calculator answers each one with the object it stored, then the
 * session ends with 00 fa. Exit status 0 when every file was sent; the
 * reason otherwise, on stderr (its last line, in French, is shown to the
 * user).
 *
 * -d OBJECT deletes OBJECT first, as ck-linux's Delete does (store_delete_
 * message: an application is named by its <name>.hpappdir folder, which
 * need not exist here): `prime-arm-envoi -d X.hpappdir X.hpappdir` replaces
 * an application instead of merging the new files into the old ones.
 *
 * --message FILE, --message-g2 FILE: a message already built, sent as it
 * is, and its file removed: what the Envoi key of the other G2 sent
 * (prime-arm-recoit). --message-g2 is the only way to a real G2: the user
 * pressed Envoi on the virtual one. It takes only an object a calculator
 * sends (objet_permis): nothing that deletes, restores, sets or updates.
 */
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "depli.h"
#include "hid.h"
#include "log.h"
#include "msg.h"
#include "noeud.h"
#include "objet.h"
#include "store.h"
#include "usbprot.h"
#include "util.h"

const char prog_name[] = "prime-arm-envoi";
const char prog_dir[] = "Emu_G2_Linux";

#define OPEN_MS 3000        /* opening, then each file, at most, without progress */
#define ANSWER_MS 3000      /* the object stored, once a file is sent */
#define CLOSE_MS 300
#define PLUG_MS 60000       /* a file dropped while the calculator starts:
                               plugged and answering within this time */
#define REAL_MS 4000        /* a real G2 is already there, or it is not */

static int fd = -1, failed, connected, sent, answers;
static uint32_t last_progress;  /* a big file (an app of 1.6 MB) takes far
                                   longer than OPEN_MS: only a link that
                                   stops moving runs out of time */

static uint32_t now_ms(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void u_write(void *ctx, const uint8_t *report, size_t n)
{
    (void)ctx;
    if (!failed && hid_write(fd, report, n) < 0) {
        logmsg("ecriture impossible (%s)", strerror(errno));
        failed = 1;
    }
}

static void u_connected(void *ctx, const uint8_t *info, size_t n)
{
    (void)ctx, (void)info, (void)n;
    connected = 1;
}

static void u_message(void *ctx, const uint8_t *m, size_t n)
{
    (void)ctx;
    if (n && m[0] == 0xf7)
        answers++;
}

static void u_progress(void *ctx, int in, int what, int64_t done,
                       int64_t total)
{
    (void)ctx, (void)what, (void)in;
    last_progress = now_ms();
    if (!in && done == total)
        sent++;
}

static const struct usbprot_ops ops = {
    u_write, u_connected, u_message, u_progress,
};

static void queue(struct usbprot *p, const uint8_t *data, size_t size)
{
    struct usbprot_msg *m = malloc(sizeof(*m) + size);

    if (!m)
        fatal("out of memory");
    m->next = NULL;
    m->size = size;
    memcpy(m->data, data, size);
    usbprot_queue(p, m);
}

/* Run the link until done() or the deadline: 0, or -1. */
static int run(struct usbprot *p, uint8_t *report, size_t rin,
               int (*done)(void), uint32_t deadline)
{
    while (!failed && !done()) {
        struct pollfd pfd = { fd, POLLIN, 0 };
        int wait = usbprot_step(p, now_ms());

        if (wait < 0)
            return -1;
        if ((int32_t)(deadline - now_ms()) <= 0
            && (int32_t)(now_ms() - last_progress) > OPEN_MS)
            return -1;
        if (wait > 50 || wait < 0)
            wait = 50;
        if (poll(&pfd, 1, wait) < 0 && errno != EINTR)
            return -1;
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))
            return -1;
        if (pfd.revents & POLLIN) {
            ssize_t r = read(fd, report, rin);

            if (r < 0 && errno != EINTR && errno != EAGAIN)
                return -1;
            if (r > 0)
                usbprot_input(p, report, (size_t)r, now_ms());
        }
    }
    return failed ? -1 : 0;
}

static int target, files;
static int is_connected(void) { return connected; }
static int all_sent(void) { return sent >= target; }
static int all_answered(void) { return answers >= files; }

int main(int argc, char **argv)
{
    char node[64];
    size_t rin, rout, n;
    struct usbprot p;
    uint8_t *report, fdmsg[7];
    int i, status = 0;
    static char *none[1];
    char **objects = none;
    uint32_t plug_end;
    uint8_t *raw = NULL;        /* --message, --message-g2 */
    size_t raw_size = 0;
    int real = argc > 1 && !strcmp(argv[1], "--message-g2");
    int is_raw = real || (argc > 1 && !strcmp(argv[1], "--message"));
    const char *g2 = real ? "la vraie G2" : "la G2 virtuelle";

    if (argc < 2 || (is_raw && argc != 3)) {
        fprintf(stderr, "usage: %s [-d OBJECT]... FILE...\n"
                "       %s --message|--message-g2 FILE\n", prog_name,
                prog_name);
        return 2;
    }
    if (is_raw) {
        int kind = 0;
        char *name;

        raw = read_file(argv[2], &raw_size);
        unlink(argv[2]);
        name = raw ? objet_nom(raw, raw_size, &kind) : NULL;
        if (!name || (real && !objet_permis(kind))) {
            logmsg("%s : pas un objet a envoyer a %s", argv[2], g2);
            return 1;
        }
        free(name);
    }
    /* the files given: folders looked through, zips unpacked, nested
       ones too (depli.c) */
    if (!raw) {
        char **given = calloc((size_t)argc, sizeof(*given));
        int k = 0, deletes = 0;

        if (!given)
            fatal("out of memory");
        for (i = 1; i < argc; i++) {
            if (!strcmp(argv[i], "-d")) {
                i++;
                deletes++;
                continue;
            }
            given[k++] = argv[i];
        }
        objects = depli(given, k);
        atexit(depli_fin);
        free(given);
        if (!objects[0] && !deletes) {
            logmsg("rien a envoyer : ni programme ni application");
            return 1;
        }
    }
    /* A file dropped while the calculator starts: the bridge plugs it in
       as soon as its USB controller runs, before the calculator answers
       (and plugs it again if the controller restarts). Until PLUG_MS, an
       opening without an answer is closed and tried again. */
    plug_end = now_ms() + (real ? REAL_MS : PLUG_MS);
    for (;;) {
        uint32_t end;

        while (!noeud_g2(!real, node, sizeof(node))) {
            if ((int32_t)(plug_end - now_ms()) <= 0) {
                logmsg("%s n'est pas branchee au PC%s", g2, real ? ""
                       : " (pont USB : sudo systeme/installer.sh)");
                return 1;
            }
            usleep(200000);
        }
        /* udev gives the session its access just after the node appears */
        end = now_ms() + 5000;
        while ((fd = hid_open(node, &rin, &rout)) < 0) {
            if (access(node, F_OK))
                break;          /* unplugged again: look for it again */
            if ((int32_t)(end - now_ms()) <= 0) {
                logmsg(access(node, R_OK | W_OK)
                       ? "acces refuse a %s (70-hp-prime.rules)"
                       : "%s est deja ouverte (CK_Linux ?) : "
                         "envoyer depuis lui", g2);
                return 1;
            }
            usleep(200000);
        }
        if (fd < 0)
            continue;
        if (!(report = malloc(rin)))
            fatal("out of memory");
        usbprot_init(&p, rin, rout, &ops, NULL);
        usbprot_open(&p, now_ms());
        if (run(&p, report, rin, is_connected, now_ms() + OPEN_MS) == 0)
            break;
        usbprot_free(&p);
        free(report);
        close(fd);
        fd = -1;
        failed = connected = 0;
        last_progress = 0;
        if ((int32_t)(plug_end - now_ms()) <= 0) {
            logmsg("%s ne repond pas", g2);
            return 1;
        }
        usleep(1000000);
    }
    /* as the CK on connection: the protocol it offers */
    msg_protocol(fdmsg);
    queue(&p, fdmsg, sizeof(fdmsg));
    target = 1;
    /* the deletions first, in their order, then the files */
    for (i = 1; !raw && i + 1 < argc; i++) {
        uint8_t *m;

        if (strcmp(argv[i], "-d"))
            continue;
        if (!(m = store_delete_message(argv[++i], MSG_PROTOCOL, &n))) {
            logmsg("%s : rien a supprimer de ce nom", argv[i]);
            status = 1;
            continue;
        }
        queue(&p, m, n);
        free(m);
        target++;
    }
    for (i = 0; objects[i]; i++) {
        uint8_t *m;

        if (!(m = store_file_message(objects[i], MSG_PROTOCOL, &n))) {
            logmsg("%s : pas un fichier de calculatrice", objects[i]);
            status = 1;
            continue;
        }
        queue(&p, m, n);
        free(m);
        target++;
        files++;
    }
    if (raw) {
        queue(&p, raw, raw_size);
        target++;
        files++;
    }
    if (run(&p, report, rin, all_sent, now_ms() + OPEN_MS * target) < 0) {
        logmsg("envoi interrompu");
        status = 1;
    } else {
        /* each object stored comes back, as the calculator's content */
        run(&p, report, rin, all_answered, now_ms() + ANSWER_MS);
    }
    usbprot_close(&p);
    {
        uint32_t end = now_ms() + CLOSE_MS;

        while ((int32_t)(end - now_ms()) > 0) {
            struct pollfd pfd = { fd, POLLIN, 0 };

            if (poll(&pfd, 1, (int)(end - now_ms())) <= 0
                || read(fd, report, rin) <= 0)
                break;
        }
    }
    usbprot_free(&p);
    close(fd);
    free(report);
    free(raw);
    return status;
}
