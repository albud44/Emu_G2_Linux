/*
 * store.c - the calculators' mirror folders and the messages that send
 * local files (store.h).
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "labels.h"
#include "msg.h"
#include "prog.h"
#include "log.h"
#include "store.h"
#include "util.h"

struct store_calc {
    char *name;
    char *dir;
};

static char *calcs_dir, *content_dir;

static char *work_folder(const char *workdir, const char *english, int id)
{
    char *name = label(english, id), *path;

    if (asprintf(&path, "%s/%s", workdir, name) < 0)
        fatal("out of memory");
    free(name);
    if (make_path(path) < 0)
        fatal("cannot create %s", path);
    return path;
}

void store_init(const char *workdir)
{
    calcs_dir = work_folder(workdir, "Calculators", 0x227);
    content_dir = work_folder(workdir, "Content", 0x226);
}

void *store_calc_new(const char *name)
{
    struct store_calc *c = calloc(1, sizeof(*c));

    if (!c || !(c->name = strdup(name))
        || asprintf(&c->dir, "%s/%s", calcs_dir, name) < 0)
        fatal("out of memory");
    if (make_path(c->dir) < 0)
        logmsg("cannot create %s", c->dir);
    empty_dir(c->dir);
    if (log_verbose)
        logmsg("calculator \"%s\": folder %s", name, c->dir);
    return c;
}

const char *store_content_dir(void)
{
    return content_dir;
}

const char *store_calc_dir(void *calc)
{
    return ((struct store_calc *)calc)->dir;
}

void store_empty_dir(void *calc)
{
    empty_dir(((struct store_calc *)calc)->dir);
}

/* ---- receiving ----------------------------------------------------------- */

/* A name that stays inside the mirror folder. */
static int safe_name(const char *s)
{
    return *s && !strchr(s, '/') && strcmp(s, ".") && strcmp(s, "..");
}

static int put(const char *dir, const char *name, const char *ext,
               const uint8_t *data, size_t size)
{
    char *path;
    int r;

    if (asprintf(&path, "%s/%s%s", dir, name, ext) < 0)
        fatal("out of memory");
    r = write_file(path, data, size);
    if (r)
        logmsg("cannot write %s", path);
    free(path);
    return r;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

/* Kind 2: the parts, each after its size (BE32): the .hpapp, the
   .hpappnote, the program, then each file as [name UTF-16 + 0][data]. */
static int put_app(const char *dir, const char *name, const uint8_t *d,
                   size_t size)
{
    static const char *const own[3] = { ".hpapp", ".hpappnote",
                                        ".hpappprgm" };
    char *app;
    size_t at = 0;
    int part = 0, r = 0;

    if (asprintf(&app, "%s/%s.hpappdir", dir, name) < 0)
        fatal("out of memory");
    remove_tree(app);
    if (make_path(app) < 0) {
        logmsg("cannot create %s", app);
        free(app);
        return -1;
    }
    while (at < size && r == 0) {
        uint32_t n;

        if (size - at < 4 || (n = be32(d + at)) > size - at - 4) {
            logmsg("%s: damaged application", name);
            r = -1;
            break;
        }
        at += 4;
        if (part < 3) {
            r = put(app, name, own[part], d + at, n);
        } else {
            size_t e = 0;
            char *file;

            while (e + 1 < n && (d[at + e] || d[at + e + 1]))
                e += 2;
            file = utf16le_to_utf8(d + at, (long)(e / 2));
            if (e + 1 >= n || !safe_name(file)) {
                logmsg("%s: file \"%s\" left out", name, file);
            } else {
                r = put(app, file, "", d + at + e + 2, n - e - 2);
            }
            free(file);
        }
        at += n;
        part++;
    }
    free(app);
    return r;
}

int store_receive(void *calc, const uint8_t *msg, size_t size)
{
    static const struct { int kind; const char *ext; } exts[] = {
        { 0, "" }, { 3, ".hplist" }, { 4, ".hpmat" }, { 5, ".hpnote" },
        { 6, ".hpprgm" }, { 9, ".hpcomplex" }, { 10, ".hpreal" },
        { 11, ".hpexammode" },
    };
    struct store_calc *c = calc;
    struct msg_object o;
    char *name;
    size_t i;
    int r = -1;

    if (msg_object(msg, size, &o))
        return -1;
    name = utf16le_to_utf8(o.name, (long)o.len);
    if (log_verbose)
        logmsg("calculator \"%s\": kind %d \"%s\", %zu bytes", c->name,
               o.kind, name, o.size);
    if (!safe_name(name)) {
        logmsg("object name \"%s\" refused, message dropped", name);
    } else if (o.kind == 2) {
        r = put_app(c->dir, name, o.data, o.size);
    } else if (o.kind == 11 && !o.size) {
        /* the CK writes no empty exam mode either */
        r = 0;
    } else {
        for (i = 0; i < sizeof(exts) / sizeof(exts[0]); i++)
            if (exts[i].kind == o.kind)
                break;
        if (i < sizeof(exts) / sizeof(exts[0]))
            r = put(c->dir, name, exts[i].ext, o.data, o.size);
        else
            logmsg("object of kind %d not handled", o.kind);
    }
    free(name);
    free(o.buf);
    return r;
}

/* ---- what the tree shows ------------------------------------------------- */

static uint8_t *object(void *calc, const char *name, const char *ext,
                       size_t *n)
{
    char *path;
    uint8_t *d;

    if (asprintf(&path, "%s/%s%s", store_calc_dir(calc), name, ext) < 0)
        fatal("out of memory");
    d = read_file(path, n);
    free(path);
    return d;
}

static int32_t le32(const uint8_t *p)
{
    return (int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24);
}

int store_list_size(void *calc, const char *name)
{
    size_t n;
    uint8_t *d = object(calc, name, ".hplist", &n);
    int size = d && n >= 8 ? le32(d + 4) : -1;

    free(d);
    return size;
}

int store_matrix_size(void *calc, const char *name, int *rows, int *cols)
{
    size_t n;
    uint8_t *d = object(calc, name, ".hpmat", &n);
    int kind = -1;

    if (d && n >= 16) {
        kind = le32(d + 4);
        *rows = le32(d + 8);
        *cols = le32(d + 12);
    }
    free(d);
    return kind;
}

/* ---- sending ------------------------------------------------------------- */

/* What a local file is sent as, by its extension (0x3d0f0, 0x3d390); an
   application is a folder (0x3e6c0). */
static const struct { const char *ext; int kind; } file_kinds[] = {
    { ".hpprgm", 6 }, { ".hpnote", 5 }, { ".hplist", 3 }, { ".hpmat", 4 },
    { ".hpexammode", 11 }, { ".hpsettings", 0 }, { ".hpvars", 0 },
    { ".hpappdir", 2 }, { ".hpcomplex", 9 }, { ".hpreal", 10 },
};

static int ends_with(const char *s, const char *end)
{
    size_t n = strlen(s), m = strlen(end);

    return n >= m && !strcmp(s + n - m, end);
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

/* One file of an application folder, other than its own three. */
struct app_file {
    char *name;
    uint16_t *wname;
    size_t wlen;
    uint8_t *data;
    size_t size;
};

/* The order of QDir's default sort, Name | IgnoreCase: by the lower-cased
   name, then by the name itself. */
static int app_file_cmp(const void *a, const void *b)
{
    const char *x = ((const struct app_file *)a)->name;
    const char *y = ((const struct app_file *)b)->name;
    int r = strcasecmp(x, y);

    return r ? r : strcmp(x, y);
}

/* An application folder dir (<name>.hpappdir), packed as 0x3e6c0 does:
   <name>.hpapp, <name>.hpappnote (may be missing) and the application's
   program (<name>.hpappprgm, prog.h; 00 00 without one), each after its
   size (BE32); then every other file of the folder (not hidden, sorted as
   QDir sorts) as [size:BE32][name UTF-16 + 0][data], the size covering
   name and data. NULL without a .hpapp. */
static uint8_t *app_bytes(const char *dir, const char *name, size_t *n)
{
    struct app_file *files = NULL;
    size_t nfiles = 0, i, app_size, note_size = 0, prog_size, total, raw_n;
    uint8_t *app, *note, *prog, *raw, *out, *p;
    char *path, *own[3];
    struct dirent *e;
    DIR *d;

    if (asprintf(&own[0], "%s.hpapp", name) < 0
        || asprintf(&own[1], "%s.hpappnote", name) < 0
        || asprintf(&own[2], "%s.hpappprgm", name) < 0
        || asprintf(&path, "%s/%s", dir, own[0]) < 0)
        fatal("out of memory");
    app = read_file(path, &app_size);
    free(path);
    if (!app || !app_size) {
        logmsg("%s: no %s", dir, own[0]);
        free(app);
        for (i = 0; i < 3; i++)
            free(own[i]);
        return NULL;
    }
    if (asprintf(&path, "%s/%s", dir, own[1]) < 0)
        fatal("out of memory");
    note = read_file(path, &note_size);
    free(path);
    if (!note)
        note_size = 0;
    if (asprintf(&path, "%s/%s", dir, own[2]) < 0)
        fatal("out of memory");
    raw = read_file(path, &raw_n);
    free(path);
    prog = raw ? prog_cable(raw, raw_n, &prog_size) : NULL;
    if (!prog) {
        if (raw)
            logmsg("%s: its program cannot be sent, the application goes "
                   "without", dir);
        if (!(prog = calloc(1, 2)))
            fatal("out of memory");
        prog_size = 2;
    }
    free(raw);

    d = opendir(dir);
    while (d && (e = readdir(d))) {
        struct app_file *f;
        struct stat st;

        if (e->d_name[0] == '.' || !strcasecmp(e->d_name, own[0])
            || !strcasecmp(e->d_name, own[1])
            || !strcasecmp(e->d_name, own[2]))
            continue;
        if (asprintf(&path, "%s/%s", dir, e->d_name) < 0)
            fatal("out of memory");
        if (stat(path, &st) || !S_ISREG(st.st_mode)) {
            free(path);
            continue;
        }
        if (!(files = realloc(files, (nfiles + 1) * sizeof(*files))))
            fatal("out of memory");
        f = &files[nfiles];
        if (!(f->data = read_file(path, &f->size))) {
            logmsg("cannot read %s, left out", path);
            free(path);
            continue;
        }
        free(path);
        if (!(f->name = strdup(e->d_name)))
            fatal("out of memory");
        f->wname = utf8_to_utf16le(f->name, &f->wlen);
        nfiles++;
    }
    if (d)
        closedir(d);
    if (nfiles)
        qsort(files, nfiles, sizeof(*files), app_file_cmp);

    total = 12 + app_size + note_size + prog_size;
    for (i = 0; i < nfiles; i++)
        total += 4 + (files[i].wlen + 1) * 2 + files[i].size;
    if (!(out = malloc(total)))
        fatal("out of memory");
    p = out;
    put_be32(p, (uint32_t)app_size);
    memcpy(p + 4, app, app_size);
    p += 4 + app_size;
    put_be32(p, (uint32_t)note_size);
    if (note_size)
        memcpy(p + 4, note, note_size);
    p += 4 + note_size;
    put_be32(p, (uint32_t)prog_size);
    memcpy(p + 4, prog, prog_size);
    p += 4 + prog_size;
    for (i = 0; i < nfiles; i++) {
        size_t w = (files[i].wlen + 1) * 2, k;

        put_be32(p, (uint32_t)(w + files[i].size));
        for (k = 0; k <= files[i].wlen; k++) {
            p[4 + 2 * k] = files[i].wname[k] & 0xff;
            p[5 + 2 * k] = files[i].wname[k] >> 8;
        }
        memcpy(p + 4 + w, files[i].data, files[i].size);
        p += 4 + w + files[i].size;
        free(files[i].name);
        free(files[i].wname);
        free(files[i].data);
    }
    *n = total;
    free(files);
    free(prog);
    free(note);
    free(app);
    for (i = 0; i < 3; i++)
        free(own[i]);
    return out;
}

uint8_t *store_raw_message(const char *path, int protocol, size_t *size)
{
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    uint8_t *data, *msg;
    uint16_t *wname;
    size_t len, n;

    if (!(data = read_file(path, &len))) {
        logmsg("cannot read %s", path);
        return NULL;
    }
    /* QFileInfo::fileName: the name with its extension */
    wname = utf8_to_utf16le(base, &n);
    msg = msg_file(0, wname, n, data, len, protocol, size);
    free(wname);
    free(data);
    return msg;
}

uint8_t *store_file_message(const char *path, int protocol, size_t *size)
{
    char *file = strdup(path), *base, *name;
    uint8_t *data = NULL, *conv = NULL, *msg = NULL;
    const uint8_t *payload = NULL;
    uint16_t *wname;
    size_t i, len, psize = 0;
    int kind = -1;

    if (!file)
        fatal("out of memory");
    /* "App.hpappdir/" names the folder */
    for (i = strlen(file); i > 1 && file[i - 1] == '/'; i--)
        file[i - 1] = 0;
    base = strrchr(file, '/') ? strrchr(file, '/') + 1 : file;
    for (i = 0; i < sizeof(file_kinds) / sizeof(file_kinds[0]); i++)
        if (ends_with(base, file_kinds[i].ext))
            kind = file_kinds[i].kind;
    if (!strcmp(base, "settings"))
        kind = 0;
    if (kind < 0) {
        logmsg("%s: not a file ck-linux can send", path);
        goto out;
    }
    if (protocol < 3) {
        /* 0x6ef90 converts objects for older calculators: not done */
        logmsg("%s: calculator protocol %d not handled", path, protocol);
        goto out;
    }
    /* the name is the file's base name, up to its first dot (QFileInfo::
       baseName) */
    if (!(name = strdup(base)))
        fatal("out of memory");
    if (strchr(name, '.'))
        *strchr(name, '.') = 0;
    if (kind == 2) {
        payload = conv = app_bytes(file, name, &psize);
    } else if ((data = read_file(file, &len))) {
        payload = data;
        psize = len;
        if (kind == 6)
            payload = conv = prog_cable(data, len, &psize);
    } else {
        logmsg("cannot read %s", path);
    }
    if (payload) {
        wname = utf8_to_utf16le(name, &len);
        msg = msg_file(kind, wname, len, payload, psize, protocol, size);
        free(wname);
    } else {
        logmsg("%s: not sent", path);
    }
    free(name);
out:
    free(conv);
    free(data);
    free(file);
    return msg;
}

int store_kind(const char *path)
{
    char *file = strdup(path), *slash;
    size_t i;
    int kind = -1;

    if (!file)
        fatal("out of memory");
    for (i = strlen(file); i > 1 && file[i - 1] == '/'; i--)
        file[i - 1] = 0;
    slash = strrchr(file, '/');
    if (slash) {
        *slash = 0;
        if (ends_with(file, ".hpappdir"))
            kind = 0x13;
        *slash = '/';
    }
    for (i = 0; kind < 0 && i < sizeof(file_kinds) / sizeof(file_kinds[0]);
         i++)
        if (ends_with(slash ? slash + 1 : file, file_kinds[i].ext))
            kind = file_kinds[i].kind;
    free(file);
    return kind;
}

uint8_t *store_delete_message(const char *path, int protocol, size_t *size)
{
    char *file = strdup(path), *base, *app = NULL, *name;
    uint16_t *wname;
    uint8_t *msg = NULL;
    size_t i, len;
    int kind = store_kind(path);

    if (!file)
        fatal("out of memory");
    for (i = strlen(file); i > 1 && file[i - 1] == '/'; i--)
        file[i - 1] = 0;
    base = strrchr(file, '/') ? strrchr(file, '/') + 1 : file;
    if (kind == 0x13) {
        /* "<app>.hpappdir/<file>" (0x3b910) */
        app = base - 1;
        while (app > file && app[-1] != '/')
            app--;
        name = strdup(app);
    } else if (kind == 2 || kind == 3 || kind == 4 || kind == 5 || kind == 6
               || kind == 11) {
        /* QFileInfo::baseName, as the name it was sent under */
        if ((name = strdup(base)) && strchr(name, '.'))
            *strchr(name, '.') = 0;
    } else {
        logmsg("%s: not an object ck-linux deletes", path);
        free(file);
        return NULL;
    }
    if (!name)
        fatal("out of memory");
    if (protocol < 3) {
        logmsg("%s: calculator protocol %d not handled", path, protocol);
    } else if (*name) {
        wname = utf8_to_utf16le(name, &len);
        msg = msg_delete(kind, wname, len, protocol, size);
        free(wname);
    }
    free(name);
    free(file);
    return msg;
}

uint8_t *store_restore_message(const char *path, int protocol, size_t *size)
{
    static const uint8_t magic[4] = { 0x7c, 0x61, 0x8a, 0xb2 };
    uint8_t *d;
    size_t n;
    int raw = 1;

    if (ends_with(path, ".hpprgm") || ends_with(path, ".hpnote")) {
        if (!(d = read_file(path, &n))) {
            logmsg("cannot read %s", path);
            return NULL;
        }
        if (ends_with(path, ".hpprgm"))
            raw = n >= 4 && !memcmp(d, magic, sizeof(magic));
        else    /* the cable's text ends with one zero, HP's with two */
            raw = n >= 4 && !d[n - 4] && !d[n - 3] && !d[n - 2]
                  && !d[n - 1];
        free(d);
    } else if (ends_with(path, ".hpcomplex") || ends_with(path, ".hpreal")) {
        raw = 0;
    }
    return raw ? store_raw_message(path, protocol, size)
        : store_file_message(path, protocol, size);
}
