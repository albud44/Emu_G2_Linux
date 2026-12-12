/*
 * hid.c - the HP Primes on hidraw (hid.h).
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "hid.h"
#include "log.h"

int hid_list(char (*nodes)[32], int *pids, int max)
{
    DIR *dir = opendir("/sys/class/hidraw");
    struct dirent *e;
    int n = 0;

    while (dir && n < max && (e = readdir(dir))) {
        char path[300], line[128];
        unsigned bus = 0, vid = 0, pid = 0;
        FILE *u;

        if (strncmp(e->d_name, "hidraw", 6))
            continue;
        snprintf(path, sizeof(path), "/sys/class/hidraw/%.64s/device/uevent",
                 e->d_name);
        if (!(u = fopen(path, "r")))
            continue;
        while (fgets(line, sizeof(line), u))
            sscanf(line, "HID_ID=%x:%x:%x", &bus, &vid, &pid);
        fclose(u);
        if (vid == 0x03f0
            && (pid == 0x0441 || pid == 0x1541 || pid == 0x2441)) {
            pids[n] = (int)pid;
            snprintf(nodes[n++], sizeof(nodes[0]), "/dev/%.24s", e->d_name);
        }
    }
    if (dir)
        closedir(dir);
    return n;
}

/* The longest input and output reports of a report descriptor, in bytes,
   as HidP_GetCaps gives them on Windows less the report id. */
static void report_lengths(const unsigned char *d, int n, size_t *in,
                           size_t *out)
{
    unsigned size = 0, count = 0, id = 0, bits[2][256];
    int i, k, r;

    memset(bits, 0, sizeof(bits));
    for (i = 0; i < n;) {
        unsigned char b = d[i];
        int len = b & 3, type = (b >> 2) & 3, tag = b >> 4;
        unsigned v = 0;

        if (len == 3)
            len = 4;
        if (b == 0xfe) {           /* long item */
            i += 3 + (i + 1 < n ? d[i + 1] : 0);
            continue;
        }
        for (k = 0; k < len && i + 1 + k < n; k++)
            v |= (unsigned)d[i + 1 + k] << (8 * k);
        i += 1 + len;
        if (type == 1) {           /* global */
            if (tag == 7)
                size = v;
            else if (tag == 8)
                id = v & 0xff;
            else if (tag == 9)
                count = v;
        } else if (type == 0 && (tag == 8 || tag == 9)) {
            bits[tag == 9][id] += size * count;
        }
    }
    *in = *out = 0;
    for (r = 0; r < 256; r++) {
        if ((bits[0][r] + 7) / 8 > *in)
            *in = (bits[0][r] + 7) / 8;
        if ((bits[1][r] + 7) / 8 > *out)
            *out = (bits[1][r] + 7) / 8;
    }
}

int hid_open(const char *node, size_t *rin, size_t *rout)
{
    struct hidraw_report_descriptor rd;
    int fd = open(node, O_RDWR | O_CLOEXEC), size = 0;

    if (fd < 0) {
        if (log_verbose)
            logmsg("%s: %s", node, strerror(errno));
        return -1;
    }
    if (flock(fd, LOCK_EX | LOCK_NB)) {
        if (log_verbose)
            logmsg("%s: held by another program", node);
        close(fd);
        return -1;
    }
    if (ioctl(fd, HIDIOCGRDESCSIZE, &size) < 0 || size <= 0
        || size > HID_MAX_DESCRIPTOR_SIZE) {
        close(fd);
        return -1;
    }
    rd.size = (unsigned)size;
    if (ioctl(fd, HIDIOCGRDESC, &rd) < 0) {
        close(fd);
        return -1;
    }
    report_lengths(rd.value, size, rin, rout);
    if (*rin < 16 || *rout < 16) {
        logmsg("%s: reports of %zu and %zu bytes, not a calculator's", node,
               *rin, *rout);
        close(fd);
        return -1;
    }
    return fd;
}

int hid_write(int fd, const unsigned char *report, size_t n)
{
    unsigned char buf[1 + 4096];
    ssize_t r;

    if (n + 1 > sizeof(buf))
        return -1;
    buf[0] = 0;
    memcpy(buf + 1, report, n);
    do
        r = write(fd, buf, n + 1);
    while (r < 0 && errno == EINTR);
    return r == (ssize_t)(n + 1) ? 0 : -1;
}
