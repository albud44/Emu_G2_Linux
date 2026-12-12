/*
 * depli.c - what is dropped on the window (or given to prime-arm-envoi),
 * made into the calculator's objects: an application's <name>.hpappdir
 * folder (one that holds <name>.hpapp) as it is; a program, note, list... file that ck-linux's store.c
 * sends; a plain folder looked through; a .zip unpacked (zip_extract of
 * ck-linux) into a temporary folder and looked through the same way,
 * with the zips it holds, down to DEPLI_NIVEAUX levels. A folder that
 * holds a <name>.hpapp without being called <name>.hpappdir is that
 * application (a link named <name>.hpappdir is made to it). A zip inside an
 * application's folder belongs to it and is left as it is. Nothing given
 * is ever changed: everything unpacked goes into the temporary folder,
 * removed by depli_fin.
 *
 * The same file in prime_emu32_arm, prime_emu_arm and prime_32_arm_640_480
 * (front/depli.c); prime_emu_apk does the same in Java (ImportActivity).
 */
#include <dirent.h>
#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "depli.h"
#include "log.h"
#include "store.h"
#include "zip.h"

#define DEPLI_NIVEAUX 8

static char **list;
static int n_list, room, made;
static char tmp[PATH_MAX];

static void add(const char *path)
{
    if (n_list + 1 >= room) {
        room = room ? 2 * room : 32;
        if (!(list = realloc(list, (size_t)room * sizeof(*list))))
            fatal("out of memory");
    }
    if (!(list[n_list++] = strdup(path)))
        fatal("out of memory");
    list[n_list] = NULL;
}

static int ends_with(const char *s, const char *end)
{
    size_t n = strlen(s), m = strlen(end);

    return n >= m && !strcasecmp(s + n - m, end);
}

static const char *base(const char *path)
{
    const char *s = strrchr(path, '/');

    return s ? s + 1 : path;
}

/* A new folder in the temporary one: path into out, 0 or -1. */
static int new_dir(const char *name, char *out, size_t n)
{
    if (!tmp[0]) {
        const char *t = getenv("TMPDIR");

        snprintf(tmp, sizeof(tmp), "%s/prime-envoi-XXXXXX", t && *t ? t : "/tmp");
        if (!mkdtemp(tmp)) {
            logmsg("dossier temporaire impossible : %s", tmp);
            tmp[0] = 0;
            return -1;
        }
    }
    snprintf(out, n, "%s/%d", tmp, ++made);
    if (mkdir(out, 0700) < 0)
        return -1;
    if (name) {
        size_t k = strlen(out);

        snprintf(out + k, n - k, "/%s", name);
        if (mkdir(out, 0700) < 0)
            return -1;
    }
    return 0;
}

static void look(const char *path, int level);

/* The <name>.hpapp a folder holds, into name (without .hpapp), or 0. */
static int app_name(const char *dir, char *name, size_t n)
{
    struct dirent **e;
    int k, i, found = 0;

    if ((k = scandir(dir, &e, NULL, alphasort)) < 0)
        return 0;
    for (i = 0; i < k; i++) {
        size_t len = strlen(e[i]->d_name);

        if (!found && len > 6 && !strcmp(e[i]->d_name + len - 6, ".hpapp")) {
            snprintf(name, n, "%.*s", (int)(len - 6), e[i]->d_name);
            found = 1;
        }
        free(e[i]);
    }
    free(e);
    return found;
}

static void look_dir(const char *dir, int level)
{
    struct dirent **e;
    char name[NAME_MAX + 1], link[PATH_MAX], real[PATH_MAX];
    int k, i;

    if (ends_with(dir, ".hpappdir")) {
        /* an application holds <name>.hpapp; Dynatris.hpappdir.zip holds
           a folder Dynatris.hpappdir/: unpacked into Dynatris.hpappdir/,
           the application is inside */
        const char *b = base(dir);
        char app[PATH_MAX];
        struct stat st;

        snprintf(app, sizeof(app), "%s/%.*s.hpapp", dir, (int)strlen(b) - 9, b);
        if (stat(app, &st) == 0 && S_ISREG(st.st_mode)) {
            add(dir);
            return;
        }
    }
    if (app_name(dir, name, sizeof(name))) {
        /* an application in a folder of another name: a link that names it */
        size_t m = strlen(name);

        if (m < sizeof(name) - 9 && realpath(dir, real)
            && new_dir(NULL, link, sizeof(link)) == 0) {
            snprintf(name + m, sizeof(name) - m, ".hpappdir");
            m = strlen(link);
            snprintf(link + m, sizeof(link) - m, "/%s", name);
            if (symlink(real, link) == 0) {
                add(link);
                return;
            }
        }
    }
    if ((k = scandir(dir, &e, NULL, alphasort)) < 0) {
        logmsg("%s : illisible", dir);
        return;
    }
    for (i = 0; i < k; i++) {
        char p[PATH_MAX];

        if (e[i]->d_name[0] != '.' && strcmp(e[i]->d_name, "__MACOSX")) {
            snprintf(p, sizeof(p), "%s/%s", dir, e[i]->d_name);
            look(p, level);
        }
        free(e[i]);
    }
    free(e);
}

static void look(const char *path, int level)
{
    struct stat st;
    int kind;

    if (stat(path, &st) < 0) {
        logmsg("%s : introuvable", path);
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        look_dir(path, level);
        return;
    }
    if (ends_with(path, ".zip")) {
        char dir[PATH_MAX], name[NAME_MAX + 1];
        const char *b = base(path);

        if (level >= DEPLI_NIVEAUX) {
            logmsg("%s : zips imbriques sur plus de %d niveaux, laisse", b,
                   DEPLI_NIVEAUX);
            return;
        }
        snprintf(name, sizeof(name), "%.*s", (int)strlen(b) - 4, b);
        if (new_dir(name, dir, sizeof(dir)) < 0 || zip_extract(path, dir) < 0) {
            logmsg("%s : zip illisible", b);
            return;
        }
        look_dir(dir, level + 1);
        return;
    }
    kind = store_kind(path);
    if (kind >= 0 && kind != 2 && kind != 0x13)
        add(path);
    else
        logmsg("%s : pas un fichier de calculatrice", base(path));
}

char **depli(char **paths, int n)
{
    int i;

    n_list = 0;
    if (!list) {
        room = 32;
        if (!(list = malloc((size_t)room * sizeof(*list))))
            fatal("out of memory");
    }
    list[0] = NULL;
    for (i = 0; i < n; i++)
        look(paths[i], 0);
    return list;
}

static int remove_one(const char *p, const struct stat *st, int flag, struct FTW *f)
{
    (void)st, (void)flag, (void)f;
    remove(p);
    return 0;
}

void depli_fin(void)
{
    int i;

    for (i = 0; list && i < n_list; i++)
        free(list[i]);
    free(list);
    list = NULL;
    n_list = room = made = 0;
    if (tmp[0])
        nftw(tmp, remove_one, 16, FTW_DEPTH | FTW_PHYS);
    tmp[0] = 0;
}
