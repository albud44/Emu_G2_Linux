/*
 * desktop.c - what the desktop provides around the SDL windows (desktop.h),
 * first written for prime-emu's capture window (capture.c).
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <SDL_image.h>

#include "desktop.h"

int desktop_in_path(const char *prog)
{
    const char *p = getenv("PATH");
    char path[PATH_MAX];
    size_t n;

    while (p && *p) {
        n = strcspn(p, ":");
        snprintf(path, sizeof(path), "%.*s/%s", (int)n, p, prog);
        if (access(path, X_OK) == 0)
            return 1;
        p += n + (p[n] == ':');
    }
    return 0;
}


/* Run argv and wait for it: stdin from in_fd (or none), stdout into out
   (or none). Its exit status, or -1. */
/* Closes every descriptor from 3 up, in a child before exec: close_range
   (Linux 5.9), else one by one. Through syscall(): glibc has no wrapper
   before 2.34, and the AppImage is built against 2.31 (from CK_Linux's
   common/src/desktop.c). */
static void close_from_3(void)
{
#ifndef SYS_close_range
#define SYS_close_range 436
#endif
    long fd, max;

    if (syscall(SYS_close_range, 3u, ~0u, 0u) == 0)
        return;
    max = sysconf(_SC_OPEN_MAX);
    if (max < 0 || max > 65536)
        max = 65536;
    for (fd = 3; fd < max; fd++)
        close((int)fd);
}

int desktop_run(char *const argv[], int in_fd, char *out, size_t n)
{
    int fd[2] = { -1, -1 }, status;
    size_t len = 0;
    ssize_t r;
    pid_t pid;

    if (out && pipe(fd) < 0)
        return -1;
    pid = fork();
    if (pid == 0) {
        if (in_fd >= 0)
            dup2(in_fd, 0);
        if (out)
            dup2(fd[1], 1);
        freopen("/dev/null", "w", stderr);
        close_from_3();
        execvp(argv[0], argv);
        _exit(127);
    }
    if (out) {
        close(fd[1]);
        while (pid > 0 && len + 1 < n
               && (r = read(fd[0], out + len, n - 1 - len)) > 0)
            len += (size_t)r;
        out[len] = 0;
        close(fd[0]);
    }
    if (pid < 0 || waitpid(pid, &status, 0) < 0)
        return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}


/* An XDG user folder (~/.config/user-dirs.dirs), else the home folder. */
void desktop_user_dir(const char *which, char *out, size_t n)
{
    const char *home = getenv("HOME") ? getenv("HOME") : ".";
    char path[PATH_MAX], line[1024], key[64];
    size_t k;
    FILE *f;

    snprintf(out, n, "%s", home);
    snprintf(path, sizeof(path), "%s/.config/user-dirs.dirs", home);
    k = (size_t)snprintf(key, sizeof(key), "XDG_%s_DIR=\"", which);
    if (!(f = fopen(path, "r")))
        return;
    while (fgets(line, sizeof(line), f)) {
        char *v = line + k, *e;

        if (strncmp(line, key, k))
            continue;
        if ((e = strchr(v, '"')))
            *e = 0;
        if (!strncmp(v, "$HOME", 5))
            snprintf(out, n, "%s%s", home, v + 5);
        else
            snprintf(out, n, "%s", v);
    }
    fclose(f);
}

void desktop_pictures_dir(char *out, size_t n)
{
    desktop_user_dir("PICTURES", out, n);
}


/* "Name (*.png);;Name (*.bmp)" (0x260) as zenity's --file-filter list. */
static int zenity_filters(const char *qt, char **out, int max)
{
    int n = 0;

    while (*qt && n < max) {
        size_t len = strstr(qt, ";;") ? (size_t)(strstr(qt, ";;") - qt)
                                       : strlen(qt);
        char *one = strndup(qt, len), *o = strrchr(one, '('), *c;

        if (o && (c = strchr(o, ')'))) {
            *c = 0;
            if (asprintf(&out[n], "--file-filter=%s) | %s", one, o + 1) >= 0)
                n++;
        }
        free(one);
        qt += len + (qt[len] ? 2 : 0);
    }
    return n;
}


enum { SAVE_FILE, OPEN_FILES, OPEN_FOLDER };

/* The desktop's file chooser, to save one file, open files (one path per
   line) or choose a folder: 1 with the chosen path(s), 0 if cancelled, -1
   without kdialog nor zenity. */
static int chooser(int open, const char *title, const char *qt_filter,
                   const char *start, char *path, size_t n)
{
    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    int kde = desk && strstr(desk, "KDE"), r = -1, nf, i;
    char *argv[20], *filters[8], *t = NULL, *f = NULL, *p;

    if ((kde || !desktop_in_path("zenity")) && desktop_in_path("kdialog")) {
        /* kdialog takes the filters one per line */
        f = strdup(qt_filter);
        while ((p = strstr(f, ";;"))) {
            *p = '\n';
            memmove(p + 1, p + 2, strlen(p + 2) + 1);
        }
        i = 0;
        argv[i++] = "kdialog";
        argv[i++] = "--title";
        argv[i++] = (char *)title;
        argv[i++] = open == OPEN_FOLDER ? "--getexistingdirectory"
                    : open ? "--getopenfilename" : "--getsavefilename";
        argv[i++] = (char *)start;
        if (open != OPEN_FOLDER)
            argv[i++] = f;
        if (open == OPEN_FILES) {
            argv[i++] = "--multiple";
            argv[i++] = "--separate-output";
        }
        argv[i] = NULL;
        r = desktop_run(argv, -1, path, n);
        free(f);
    } else if (desktop_in_path("zenity")) {
        nf = open == OPEN_FOLDER ? 0 : zenity_filters(qt_filter, filters, 8);
        i = 0;
        argv[i++] = "zenity";
        argv[i++] = "--file-selection";
        if (open == OPEN_FOLDER) {
            argv[i++] = "--directory";
        } else if (open) {
            argv[i++] = "--multiple";
            argv[i++] = "--separator=\n";
        } else {
            argv[i++] = "--save";
            argv[i++] = "--confirm-overwrite";  /* GTK 4 asks by itself */
        }
        if (asprintf(&t, "--title=%s", title) >= 0)
            argv[i++] = t;
        if (asprintf(&f, "--filename=%s", start) >= 0)
            argv[i++] = f;
        memcpy(argv + i, filters, (size_t)nf * sizeof(char *));
        argv[i + nf] = NULL;
        r = desktop_run(argv, -1, path, n);
        free(t);
        free(f);
        while (nf > 0)
            free(filters[--nf]);
    } else {
        return -1;
    }
    /* one path per line, without the last newline */
    i = (int)strlen(path);
    while (i > 0 && path[i - 1] == '\n')
        path[--i] = 0;
    if (open != OPEN_FILES)
        path[strcspn(path, "\n")] = 0;
    return r == 0 && path[0] ? 1 : 0;
}

int desktop_choose_file(const char *title, const char *qt_filter,
                        const char *start, char *path, size_t n)
{
    return chooser(SAVE_FILE, title, qt_filter, start, path, n);
}

int desktop_open_files(const char *title, const char *qt_filter,
                       const char *start, char *paths, size_t n)
{
    return chooser(OPEN_FILES, title, qt_filter, start, paths, n);
}

int desktop_choose_folder(const char *title, const char *start, char *path,
                          size_t n)
{
    char dir[4096];

    /* zenity starts inside a folder given with its last slash */
    snprintf(dir, sizeof(dir), "%s/", start);
    return chooser(OPEN_FOLDER, title, "", dir, path, n);
}

int desktop_ask_text(const char *title, const char *label,
                     const char *initial, char *out, size_t n)
{
    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    int kde = desk && strstr(desk, "KDE"), r;
    char *argv[8], *t = NULL, *l = NULL, *e = NULL;

    if ((kde || !desktop_in_path("zenity")) && desktop_in_path("kdialog")) {
        argv[0] = "kdialog";
        argv[1] = "--title";
        argv[2] = (char *)title;
        argv[3] = "--inputbox";
        argv[4] = (char *)label;
        argv[5] = (char *)initial;
        argv[6] = NULL;
        r = desktop_run(argv, -1, out, n);
    } else if (desktop_in_path("zenity")) {
        if (asprintf(&t, "--title=%s", title) < 0
            || asprintf(&l, "--text=%s", label) < 0
            || asprintf(&e, "--entry-text=%s", initial) < 0)
            return -1;
        argv[0] = "zenity";
        argv[1] = "--entry";
        argv[2] = t;
        argv[3] = l;
        argv[4] = e;
        argv[5] = NULL;
        r = desktop_run(argv, -1, out, n);
        free(t);
        free(l);
        free(e);
    } else {
        return -1;
    }
    out[strcspn(out, "\n")] = 0;
    return r == 0 ? 1 : 0;
}

const char *desktop_copy_png(SDL_Surface *s)
{
    static char *wl[] = { "wl-copy", "--type", "image/png", NULL };
    static char *x11[] = { "xclip", "-selection", "clipboard", "-t",
                           "image/png", "-i", NULL };
    char **argv = getenv("WAYLAND_DISPLAY") && desktop_in_path("wl-copy")
                  ? wl : desktop_in_path("xclip") ? x11
                  : desktop_in_path("wl-copy") ? wl : NULL;
    static char tmp[PATH_MAX];
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    SDL_RWops *rw = NULL;
    FILE *fp;
    int fd, ok = 0;

    if (!argv)
        return "xclip / wl-copy ?";
    snprintf(tmp, sizeof(tmp), "%s/prime-copy-XXXXXX", dir);
    if ((fd = mkstemp(tmp)) < 0)
        return tmp;
    unlink(tmp);
    if ((fp = fdopen(dup(fd), "wb")))
        rw = SDL_RWFromFP(fp, SDL_TRUE);
    if (s && rw && IMG_SavePNG_RW(s, rw, 0) == 0)
        ok = 1;
    if (rw)
        SDL_RWclose(rw);
    if (ok && lseek(fd, 0, SEEK_SET) == 0
        && desktop_run(argv, fd, NULL, 0) == 0)
        ok = 2;
    close(fd);
    return ok == 2 ? NULL : ok ? argv[0] : IMG_GetError();
}
