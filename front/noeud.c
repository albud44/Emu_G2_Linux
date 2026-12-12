/*
 * noeud.c - the hidraw node of a G2 (noeud.h).
 */
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "noeud.h"

int noeud_g2(int virtuelle, char *node, size_t n)
{
    DIR *d = opendir("/sys/class/hidraw");
    struct dirent *e;
    int found = 0;

    while (d && !found && (e = readdir(d))) {
        char path[PATH_MAX], real[PATH_MAX], line[128];
        FILE *u;

        if (strncmp(e->d_name, "hidraw", 6))
            continue;
        snprintf(path, sizeof(path), "/sys/class/hidraw/%s/device", e->d_name);
        if (!realpath(path, real)
            || !strstr(real, "/dummy_hcd") == !!virtuelle)
            continue;
        snprintf(path, sizeof(path), "/sys/class/hidraw/%s/device/uevent",
                 e->d_name);
        if (!(u = fopen(path, "r")))
            continue;
        while (fgets(line, sizeof(line), u))
            if (!strncmp(line, "HID_ID=0003:000003F0:00002441", 29)) {
                snprintf(node, n, "/dev/%s", e->d_name);
                found = 1;
            }
        fclose(u);
    }
    if (d)
        closedir(d);
    return found;
}
