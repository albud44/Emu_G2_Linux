/*
 * recoit.c - prime-arm-recoit [--vers-g2] DIR: the Envoi key, between a
 * real G2 and the virtual one.
 *
 * They are two USB devices of the PC: nothing joins them, and with no
 * program reading it a G2's Envoi waits for ever, its keys dead. This
 * program reads one of them and gives what its Envoi key sends to the
 * other, through prime-arm-envoi. One process for each way (prime.sh
 * starts both):
 *
 *   prime-arm-recoit DIR             from the real G2 to the virtual one
 *   prime-arm-recoit --vers-g2 DIR   from the virtual G2 to the real one
 *
 * Reading is all the sender asks (the G2, 2026-11-02: J3D, 1 233 289 bytes
 * in 1206 reports of 1024 bytes, 1.4 s, nothing written; the virtual G2
 * does the same, 2026-12-10): a report is a frame number, 0 to 254 then 0
 * again, then the message, with no acknowledgement. Its hidraw is opened
 * O_RDONLY, and its flock is left free, so ck-linux can open it. What
 * starts while ck-linux or prime-arm-envoi holds it is theirs.
 *
 * No echo: a calculator answers what it receives with the object it
 * stored, and this program reads that too. But an answer is in the framing
 * of a session (usbprot.h), whose frames are never numbered 0; only a
 * message that starts with a frame 0 is an Envoi.
 *
 * The messages wait in DIR; prime-arm-envoi takes them away. One that does
 * not arrive is not kept: the calculator that sent it still has the object.
 * Reports keep being read while one is sent: the kernel keeps only 64 of
 * them for a reader.
 *
 * --essai DIR FILE: the reports of FILE, each of 1024 bytes, instead of a
 * G2: the messages stay in DIR, nothing is sent.
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "log.h"
#include "noeud.h"
#include "objet.h"
#include "util.h"

const char prog_name[] = "prime-arm-recoit";
const char prog_dir[] = "Emu_G2_Linux";

#define REPORT 1024         /* the G2's reports; the buffer takes any size */
#define MAX_MSG (64u << 20)
#define QUIET_MS 2000       /* a message that stops moving is lost */
#define SEARCH_MS 500       /* between two looks for the G2 */
#define MAX_WAITING 64

static const char *dir;
static char envoi[PATH_MAX];
static pid_t child = -1;
static char *waiting[MAX_WAITING];
static int n_waiting, n_saved, essai;
static int to_real;         /* --vers-g2 */
static const char *from = "la vraie G2", *to = "la G2 virtuelle";

static int fd = -1;
static uint8_t *msg;        /* the message being received */
static size_t want, have;
static int next_frame;
static uint32_t last_ms;

static uint32_t now_ms(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

/* ck-linux or prime-arm-envoi holds the sender (hid_open). */
static int held_by_other(void)
{
    if (essai)
        return 0;
    if (flock(fd, LOCK_SH | LOCK_NB))
        return 1;
    flock(fd, LOCK_UN);
    return 0;
}

static void drop_message(void)
{
    free(msg);
    msg = NULL;
}

/* A whole message: put in DIR, queued for the other G2. */
static void message_done(void)
{
    int kind = 0;
    char *path, *name = objet_nom(msg, want, &kind);

    if (!name) {
        logmsg("message de %s illisible : rien n'est envoye", from);
        drop_message();
        return;
    }
    logmsg("recu de %s : \"%s\", genre %d, %zu octets", from, name, kind,
           want);
    if (to_real && !objet_permis(kind)) {
        logmsg("genre %d : jamais envoye a une vraie G2", kind);
    } else if (n_waiting == MAX_WAITING) {
        logmsg("trop d'envois en attente : \"%s\" perdu", name);
    } else {
        if (make_path(dir) < 0
            || asprintf(&path, "%s/%d-%d.msg", dir, (int)getpid(),
                        ++n_saved) < 0)
            fatal("%s : impossible d'y ecrire", dir);
        if (write_file(path, msg, want)) {
            logmsg("%s : impossible de l'ecrire", path);
            free(path);
        } else if (essai) {
            free(path);
        } else {
            waiting[n_waiting++] = path;
        }
    }
    free(name);
    drop_message();
}

static void report(const uint8_t *r, size_t n)
{
    size_t take;

    if (n < 8)
        return;
    if (!msg) {
        uint32_t size;

        if (r[0] || r[1] != 0xf7 || held_by_other())
            return;
        size = (uint32_t)r[3] << 24 | r[4] << 16 | r[5] << 8 | r[6];
        if (size > MAX_MSG - 6 || !(msg = malloc(size + 6u)))
            return;
        want = size + 6u;
        have = 0;
        next_frame = 0;
    } else if (r[0] != next_frame) {
        logmsg("trame %d au lieu de %d : envoi de %s perdu", r[0],
               next_frame, from);
        drop_message();
        return;
    }
    take = n - 1 < want - have ? n - 1 : want - have;
    memcpy(msg + have, r + 1, take);
    have += take;
    next_frame = next_frame == 254 ? 0 : next_frame + 1;
    last_ms = now_ms();
    if (have == want)
        message_done();
}

/* prime-arm-envoi on the next message; its stderr is this log. */
static void watch_child(void)
{
    char *path;
    int st;

    if (child > 0) {
        if (waitpid(child, &st, WNOHANG) != child)
            return;
        child = -1;
        if (WIFEXITED(st) && !WEXITSTATUS(st))
            logmsg("arrive dans %s", to);
        else
            logmsg("pas arrive dans %s", to);
    }
    if (!n_waiting)
        return;
    path = waiting[0];
    memmove(waiting, waiting + 1, --n_waiting * sizeof(waiting[0]));
    child = fork();
    if (child == 0) {
        execl(envoi, envoi, to_real ? "--message-g2" : "--message", path,
              (char *)NULL);
        _exit(127);
    }
    if (child < 0)
        fatal("fork");
    free(path);
}

static int run_essai(const char *file)
{
    size_t n, at;
    uint8_t *d = read_file(file, &n);

    if (!d)
        fatal("%s : illisible", file);
    essai = 1;
    for (at = 0; at + REPORT <= n; at += REPORT)
        report(d + at, REPORT);
    logmsg("%d message(s), %s", n_saved, msg ? "un incomplet" : "aucun en cours");
    free(d);
    return n_saved ? 0 : 1;
}

int main(int argc, char **argv)
{
    uint8_t r[4096];

    if (argc > 1 && !strcmp(argv[1], "--vers-g2")) {
        to_real = 1;
        from = "la G2 virtuelle";
        to = "la vraie G2";
        argc--;
        argv++;
    }
    if (argc == 4 && !strcmp(argv[1], "--essai")) {
        dir = argv[2];
        return run_essai(argv[3]);
    }
    if (argc != 2 || argv[1][0] == '-') {
        fprintf(stderr, "usage: %s [--vers-g2] DIR\n"
                "       %s [--vers-g2] --essai DIR FILE\n",
                prog_name, prog_name);
        return 2;
    }
    dir = argv[1];
    /* prime-arm-envoi is built next to this program */
    {
        ssize_t n = readlink("/proc/self/exe", envoi, sizeof(envoi) - 20);

        if (n <= 0 || !strrchr((envoi[n] = 0, envoi), '/'))
            fatal("prime-arm-envoi introuvable");
        strcpy(strrchr(envoi, '/') + 1, "prime-arm-envoi");
    }
    for (;;) {
        struct pollfd pfd = { fd, POLLIN, 0 };

        watch_child();
        if (fd < 0) {
            char node[64];

            if (noeud_g2(to_real, node, sizeof(node))) {
                fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                if (fd >= 0)
                    logmsg("%s sur %s, en lecture seule", from, node);
            }
            if (fd < 0) {
                poll(NULL, 0, SEARCH_MS);
                continue;
            }
            pfd.fd = fd;
        }
        if (poll(&pfd, 1, 100) < 0 && errno != EINTR)
            fatal("poll");
        for (;;) {
            ssize_t n = read(fd, r, sizeof(r));

            if (n > 0) {
                report(r, (size_t)n);
            } else if (n < 0 && errno == EINTR) {
                continue;
            } else {
                if (n < 0 && errno == EAGAIN)
                    break;
                logmsg("%s debranchee", from);
                close(fd);
                fd = -1;
                if (msg) {
                    logmsg("envoi de %s perdu", from);
                    drop_message();
                }
                break;
            }
        }
        if (msg && (int32_t)(now_ms() - last_ms) > QUIET_MS) {
            logmsg("%s s'est tue au milieu d'un envoi : perdu", from);
            drop_message();
        }
    }
}
