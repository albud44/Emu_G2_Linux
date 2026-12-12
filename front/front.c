/*
 * front.c - Emu_G2_Linux's window: the Android app's drawn keyboard
 * (scripts/clavier.py) around the G2's screen.
 *
 * QEMU runs headless (scripts/prime.sh). Its DDR is a shared file: the
 * screen is read straight from the LCDIF frame buffer there, every 25 ms.
 * Keys close switches of the G2's key matrix through the KPP's VM ingress
 * (qtest socket), ON goes through the SNVS power-key ingress; a click on
 * the screen is a touch, sent as a QEMU pointer event (QMP) that patch 02
 * turns into Ilitek reports. Two fingers go as multi-touch events: the
 * wheel pinches around the pointer, the right button holds two fingers
 * mirrored about the screen's center.
 *
 * PC keys go through the skin's bindings, as in prime-emu: a key found in
 * a binding's shift or alpha list is typed as Shift or Alpha, then the
 * key, since the G2 has no virtual shifted codes. Ctrl is the Shift key.
 * When the calculator has powered off, the skin's ON key resets the VM:
 * the OS boots again on its NAND, as after a cold start. Closing the
 * window powers the calculator off first (Shift held, On held), so that
 * the firmware saves its state in the NAND before prime.sh stops QEMU.
 *
 * The menus are laid out as prime-emu draws HP's emulator's (menu.c,
 * capture.c, desktop.c copied from there), with our own texts, in English
 * and French (conf.c), in a free font of the system: nothing comes from
 * HP's emulator. Calculator > Reset ends with status 3: prime.sh then
 * puts back the NAND as installed and starts again.
 *
 * Files dropped on the window go to the calculator over its USB link, as
 * ck-linux sends them: prime-arm-envoi (envoi.c, next to this program)
 * runs beside the window; when it fails, its last line is shown.
 *
 * No firmware comes with Emu_G2_Linux: with --welcome (no QEMU, prime.sh
 * finds no NAND), the window asks for HP's G2 firmware, its zip or its
 * HPPrime_OS.img, chosen or dropped, and ends with status 4 for prime.sh to
 * install it. HP's update program takes only HP's own firmware. Skins > 1:1 view and 2:1 view size
 * the window so that one pixel of the calculator's screen is one or two
 * pixels of the PC's.
 */
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "capture.h"
#include "desktop.h"
#include "front.h"
#include "menu.h"
#include "skin.h"

#define DDR_BYTES (256u << 20)
#define LCDIF_CTRL 0x021c8000u
#define LCDIF_CUR_BUF 0x021c8040u
#define KPP_INGRESS 0x020b8008u
#define SNVS_PWRKEY 0x020cc0fcu
#define FB_W 320
#define FB_H 240
#define KEY_ON 46
#define KEY_ALPHA 36
#define KEY_SHIFT 41
#define KEY_ENTER 30
#define STEP_MS 60          /* hold and gap of a typed key */
#define EXIT_RESET 3        /* Calculator > Reset, for prime.sh */
#define EXIT_UPDATE 4       /* a firmware to install, for prime.sh */


/* Menu actions */
enum {
    ACT_NONE = -1, ACT_TITLE = 1, ACT_RESET, ACT_UPDATE, ACT_EXIT, ACT_COPY,
    ACT_PASTE, ACT_SHOT, ACT_PREFS, ACT_HELP_EMU, ACT_HELP_QUICK,
    ACT_HELP_USER, ACT_HELP_DS, ACT_WEB, ACT_ABOUT,
    ACT_VIEW1, ACT_VIEW2,
    ACT_LANG = 100,     /* + language number */
    ACT_SKIN = 200,     /* + index in the skin list */
};

/* GETKEY code -> G2 key matrix position (row << 4 | column), from
   Lefony-OS keymap.inc, matched by the skins' key names. */
static const uint8_t matrix[51] = {
    0x44, 0x42, 0x54, 0x57, 0x46, 0x43, 0x41, 0x17, 0x71, 0x53, 0x51, 0x40,
    0x45, 0x52,                                     /* apps .. menu */
    0x25, 0x27, 0x22, 0x21, 0x24, 0x20,             /* vars .. del */
    0x37, 0x26, 0x35, 0x34, 0x33, 0x32,             /* x^y .. log */
    0x31, 0x30, 0x47, 0x60, 0x70,                   /* x2 .. enter */
    0x10, 0x62, 0x61, 0x50, 0x12,                   /* eex 7 8 9 / */
    0x23, 0x65, 0x64, 0x63, 0x13,                   /* alpha 4 5 6 * */
    0x36, 0x55, 0x67, 0x66, 0x14,                   /* shift 1 2 3 - */
    0xff, 0x11, 0x56, 0x16, 0x15,                   /* on 0 . space + */
};

static int qtest_fd = -1, qmp_fd = -1;
static FILE *qtest_in, *qmp_in;

static void die(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static int connect_unix(const char *dir, const char *name)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    snprintf(a.sun_path, sizeof(a.sun_path), "%s/%s", dir, name);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
        die("cannot connect to %s: %s", a.sun_path, strerror(errno));
    return fd;
}

/* One qtest command; its reply line ("OK ..."), or NULL if QEMU is gone. */
static const char *qtest(const char *fmt, ...)
{
    static char reply[256];
    char line[128];
    va_list ap;
    int n;

    if (qtest_fd < 0)
        return NULL;            /* --welcome: no QEMU */
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (write(qtest_fd, line, n) != n || !fgets(reply, sizeof(reply), qtest_in))
        return NULL;
    return reply;
}

/* One QMP command; 1 if it returned, 0 on error, -1 if QEMU is gone.
   The reply's text is left in `out` when given. */
static int qmp(const char *json, char *out, size_t n)
{
    char line[4096];

    if (qmp_fd < 0)
        return -1;
    if (write(qmp_fd, json, strlen(json)) != (ssize_t)strlen(json))
        return -1;
    while (fgets(line, sizeof(line), qmp_in)) {
        if (strstr(line, "\"return\"")) {
            if (out)
                snprintf(out, n, "%s", line);
            return 1;
        }
        if (strstr(line, "\"error\""))
            return 0;
    }
    return -1;
}

/* ---- keys ---------------------------------------------------------------- */

static int held[51];

static void matrix_key(int code, int down)
{
    if (code < 0 || code > 50)
        return;
    held[code] = down;
    if (code == KEY_ON)
        qtest("writel 0x%x %d\n", SNVS_PWRKEY, down);
    else
        qtest("writew 0x%x 0x%x\n", KPP_INGRESS,
              (down ? 0x8000 : 0) | (matrix[code] >> 4) << 8 |
              (matrix[code] & 15));
}

/* Typed keys: a queue of switch changes, STEP_MS apart (a paste fills
   it too). */
#define QUEUE 2048
static struct { int code, down; } queue[QUEUE];
static int q_head, q_len;
static uint32_t q_next;

static void push(int code, int down)
{
    if (q_len < QUEUE) {
        queue[(q_head + q_len) % QUEUE].code = code;
        queue[(q_head + q_len) % QUEUE].down = down;
        q_len++;
    }
}

/* A calculator code from the skin (+ 51 per binding list): its modifier
   first, then the key. */
static void type_code(int code)
{
    int key = code % SKIN_CODE_STRIDE, kind = code / SKIN_CODE_STRIDE;

    if (kind == BIND_SHIFT || kind == BIND_ALPHA) {
        push(kind == BIND_SHIFT ? KEY_SHIFT : KEY_ALPHA, 1);
        push(kind == BIND_SHIFT ? KEY_SHIFT : KEY_ALPHA, 0);
    }
    push(key, 1);
    push(key, 0);
}

/* A lowercase letter: Shift, Alpha, then the key of its uppercase one
   (the letter's Alpha binding), as typed on the calculator. */
static void type_lower(int key)
{
    push(KEY_SHIFT, 1);
    push(KEY_SHIFT, 0);
    push(KEY_ALPHA, 1);
    push(KEY_ALPHA, 0);
    push(key, 1);
    push(key, 0);
}

static void run_queue(void)
{
    uint32_t now = SDL_GetTicks();

    if (!q_len || now < q_next)
        return;
    matrix_key(queue[q_head].code, queue[q_head].down);
    q_head = (q_head + 1) % QUEUE;
    q_len--;
    q_next = now + STEP_MS;
}

/* Non-printable PC keys as Qt keys, as prime-emu's front_sdl.c does. */
static int special_qtkey(SDL_Keycode k)
{
    switch (k) {
    case SDLK_ESCAPE: return 0x01000000;
    case SDLK_TAB: return 0x01000001;
    case SDLK_BACKSPACE: return 0x01000003;
    case SDLK_RETURN: return 0x01000004;
    case SDLK_KP_ENTER: return 0x01000005;
    case SDLK_INSERT: return 0x01000006;
    case SDLK_DELETE: return 0x01000007;
    case SDLK_CLEAR: return 0x0100000b;
    case SDLK_HOME: return 0x01000010;
    case SDLK_END: return 0x01000011;
    case SDLK_LEFT: return 0x01000012;
    case SDLK_UP: return 0x01000013;
    case SDLK_RIGHT: return 0x01000014;
    case SDLK_DOWN: return 0x01000015;
    case SDLK_PAGEUP: return 0x01000016;
    case SDLK_PAGEDOWN: return 0x01000017;
    case SDLK_HELP: return 0x01000058;
    default:
        if (k >= SDLK_F1 && k <= SDLK_F12)
            return 0x01000030 + (int)(k - SDLK_F1);
        return -1;
    }
}

static int lookup(const struct skin *s, int qtkey, int shift)
{
    int code = skin_key_for(s, qtkey + (shift ? QT_SHIFT : 0));

    if (code < 0)
        code = skin_key_for(s, shift ? qtkey : qtkey + QT_SHIFT);
    if (code < 0 && shift)
        code = skin_key_for(s, qtkey);
    return code;
}

/* A plain key follows the PC key (held arrows repeat); a shifted or
   alpha one is typed on key down. */
static int pc_key_code[SDL_NUM_SCANCODES];

/* A PC key; returns the menu action of a shortcut, else ACT_NONE. */
static int on_key(const struct skin *s, const SDL_KeyboardEvent *e)
{
    int q, code, a = ACT_NONE;

    if (e->repeat)
        return ACT_NONE;
    if (e->keysym.sym == SDLK_LCTRL || e->keysym.sym == SDLK_RCTRL) {
        matrix_key(KEY_SHIFT, e->type == SDL_KEYDOWN);
        return ACT_NONE;
    }
    /* the menus' shortcuts take precedence, as Qt's do */
    if (e->type == SDL_KEYDOWN && (e->keysym.mod & KMOD_CTRL)) {
        if (e->keysym.sym == SDLK_v)
            a = ACT_PASTE;
        else if (e->keysym.sym == SDLK_q)
            a = ACT_EXIT;
        if (a != ACT_NONE) {
            /* Shift toggles: release it and press it again, before what
               the shortcut types, so that the calculator is not left
               shifted */
            matrix_key(KEY_SHIFT, 0);
            push(KEY_SHIFT, 1);
            push(KEY_SHIFT, 0);
            return a;
        }
    }
    q = special_qtkey(e->keysym.sym);
    if (q < 0)
        return ACT_NONE; /* printable: comes as text input */
    if (e->type == SDL_KEYDOWN) {
        code = lookup(s, q, (e->keysym.mod & KMOD_SHIFT) != 0);
        if (code < 0)
            return ACT_NONE;
        if (code < SKIN_CODE_STRIDE) {
            pc_key_code[e->keysym.scancode] = code + 1;
            matrix_key(code, 1);
        } else {
            type_code(code);
        }
    } else if (pc_key_code[e->keysym.scancode]) {
        matrix_key(pc_key_code[e->keysym.scancode] - 1, 0);
        pc_key_code[e->keysym.scancode] = 0;
    }
    return ACT_NONE;
}

static void on_text(const struct skin *s, const char *utf8)
{
    const unsigned char *u = (const unsigned char *)utf8;
    int c, code;

    if (u[0] < 0x80)
        c = u[0];
    else if ((u[0] & 0xE0) == 0xC0)
        c = (u[0] & 0x1F) << 6 | (u[1] & 0x3F);
    else
        return;
    if (c >= 'a' && c <= 'z') {
        code = lookup(s, c - 32, 0);
        if (code / SKIN_CODE_STRIDE == BIND_ALPHA)
            type_lower(code % SKIN_CODE_STRIDE);
        else if (code >= 0)
            type_code(code);
        return;
    }
    code = lookup(s, c, 0);
    if (code >= 0)
        type_code(code);
}

/* ---- touch --------------------------------------------------------------- */

/* A contact at (x, y) in screen pixels: down, moved, or released (no
   position, so that no last report goes to a stale point). */
enum { TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP };

static void touch(int x, int y, int what)
{
    static const char head[] =
        "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[";
    char json[512];

    if (what == TOUCH_UP) {
        snprintf(json, sizeof(json), "%s{\"type\":\"btn\",\"data\":"
                 "{\"down\":false,\"button\":\"left\"}}]}}\n", head);
    } else {
        int n = snprintf(json, sizeof(json),
            "%s{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":%d}},"
            "{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":%d}}",
            head, x * 0x7fff / (FB_W - 1), y * 0x7fff / (FB_H - 1));

        snprintf(json + n, sizeof(json) - n, "%s]}}\n",
                 what == TOUCH_DOWN ? ",{\"type\":\"btn\",\"data\":"
                 "{\"down\":true,\"button\":\"left\"}}" : "");
    }
    qmp(json, NULL, 0);
}

/* Two fingers, multi-touch slots 0 and 1, put down, moved or lifted
   together. */
static void mtt(char *json, size_t size, int *n, const char *type, int slot,
                char axis, int value)
{
    *n += snprintf(json + *n, size - *n, "%s{\"type\":\"mtt\",\"data\":"
                   "{\"type\":\"%s\",\"slot\":%d,\"tracking-id\":%d,"
                   "\"axis\":\"%c\",\"value\":%d}}",
                   json[*n - 1] == '[' ? "" : ",", type, slot, slot + 1, axis,
                   value);
}

static void touch2(int x0, int y0, int x1, int y1, int what)
{
    char json[1024];
    int n, i, x[2] = { x0, x1 }, y[2] = { y0, y1 };

    n = snprintf(json, sizeof(json),
                 "{\"execute\":\"input-send-event\",\"arguments\":"
                 "{\"events\":[");
    for (i = 0; i < 2; i++) {
        if (what == TOUCH_UP) {
            mtt(json, sizeof(json), &n, "end", i, 'x', 0);
            continue;
        }
        if (what == TOUCH_DOWN)
            mtt(json, sizeof(json), &n, "begin", i, 'x', 0);
        mtt(json, sizeof(json), &n, "data", i, 'x', x[i] * 0x7fff / (FB_W - 1));
        mtt(json, sizeof(json), &n, "data", i, 'y', y[i] * 0x7fff / (FB_H - 1));
    }
    snprintf(json + n, sizeof(json) - n, "]}}\n");
    qmp(json, NULL, 0);
}

/* A wheel notch is a pinch around the pointer: two fingers PINCH_NEAR and
   PINCH_FAR apart on each side, moved in PINCH_STEPS of PINCH_MS (apart
   to zoom in, together to zoom out). HP ignores moves under 2 pixels. */
#define PINCH_NEAR 20
#define PINCH_FAR 50
#define PINCH_STEPS 6
#define PINCH_MS 25
static struct { int x, y, dir, step, pending; uint32_t next; } pinch;

static void wheel_pinch(int x, int y, int dir)
{
    if (pinch.pending * dir < 4)
        pinch.pending += dir;
    pinch.x = x < PINCH_FAR ? PINCH_FAR
            : x > FB_W - 1 - PINCH_FAR ? FB_W - 1 - PINCH_FAR : x;
    pinch.y = y;
}

static void run_pinch(void)
{
    uint32_t now = SDL_GetTicks();
    int d;

    if (now < pinch.next)
        return;
    if (!pinch.dir) {
        if (!pinch.pending)
            return;
        pinch.dir = pinch.pending > 0 ? 1 : -1;
        pinch.pending -= pinch.dir;
        pinch.step = 0;
    } else if (++pinch.step > PINCH_STEPS) {
        touch2(0, 0, 0, 0, TOUCH_UP);
        pinch.dir = 0;
        pinch.next = now + 2 * PINCH_MS;
        return;
    }
    d = PINCH_NEAR + (PINCH_FAR - PINCH_NEAR) * pinch.step / PINCH_STEPS;
    if (pinch.dir < 0)
        d = PINCH_FAR + PINCH_NEAR - d;
    touch2(pinch.x - d, pinch.y, pinch.x + d, pinch.y,
           pinch.step ? TOUCH_MOVE : TOUCH_DOWN);
    pinch.next = now + PINCH_MS;
}

/* ---- window and skin ----------------------------------------------------- */

static SDL_Window *win;
static SDL_Renderer *ren;
static TTF_Font *font;
static int font_px;
static struct skin skin;
static SDL_Texture *pic, *pressed;
static int pw, ph;          /* skin picture size */
static int title_hidden;    /* Calculator > Hide title bar */
static float scale = 1;     /* skin picture to output pixels */
static int view = 2;        /* Skins > 1:1 or 2:1 view, 0 when resized */
static int welcome;         /* --welcome: no firmware yet, no QEMU */
static int ox, oy;          /* where the skin picture starts */
static uint8_t *ddr;        /* the VM's DDR, shared with QEMU */
static int off;             /* the calculator has powered off */

/* A picture of the installation's images/ folder (the working folder). */
static SDL_Texture *load_texture(const char *file)
{
    char path[PATH_MAX];
    SDL_Surface *p;
    SDL_Texture *t;

    if (!file[0])
        return NULL;
    snprintf(path, sizeof(path), "images/%s", file);
    if (!(p = IMG_Load(path))) {
        logmsg("cannot load %s: %s", path, IMG_GetError());
        return NULL;
    }
    t = SDL_CreateTextureFromSurface(ren, p);
    SDL_FreeSurface(p);
    return t;
}

/* Window coordinates to renderer output pixels (they differ on HiDPI). */
static void to_output(int *x, int *y)
{
    int ww, wh, ow, oh;

    SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    if (ww > 0 && wh > 0) {
        *x = *x * ow / ww;
        *y = *y * oh / wh;
    }
}

/* Output pixels to skin picture coordinates. */
static void to_skin(int x, int y, int *sx, int *sy)
{
    *sx = (int)((x - ox) / scale);
    *sy = (int)((y - oy) / scale);
}

/* Output pixels to calculator screen pixels: 1 if on the screen. */
static int to_screen(int x, int y, int *cx, int *cy)
{
    int sx, sy;

    to_skin(x, y, &sx, &sy);
    *cx = (sx - skin.screen_x) * FB_W / skin.screen_w;
    *cy = (sy - skin.screen_y) * FB_H / skin.screen_h;
    return sx >= skin.screen_x && sx < skin.screen_x + skin.screen_w
        && sy >= skin.screen_y && sy < skin.screen_y + skin.screen_h;
}

static SDL_Rect out_rect(int x, int y, int w, int h)
{
    int x0 = (int)(x * scale), y0 = (int)(y * scale);

    return (SDL_Rect){ ox + x0, oy + y0, (int)((x + w) * scale) - x0,
                       (int)((y + h) * scale) - y0 };
}

/* The menu font follows the skin's scale, about 9 px per unit, in the
   calculator's own typeface. */
static void set_font(float s)
{
    int px = (int)(9 * s + 0.5f);

    px = px < 12 ? 12 : px > 32 ? 32 : px;
    if (font && px == font_px)
        return;
    if (font)
        TTF_CloseFont(font);
    font = TTF_OpenFont(front_font_path(), px);
    if (!font)
        logmsg("menu font: %s", TTF_GetError());
    font_px = px;
    menu_setup(ren, font);
}

/* Fit the skin under the menu bar, centred. */
static void layout(void)
{
    int ow, oh, bh;
    float sw, sh;

    SDL_GetRendererOutputSize(ren, &ow, &oh);
    set_font((float)ow / pw < (float)oh / ph ? (float)ow / pw
                                              : (float)oh / ph);
    bh = menu_bar_height();
    sw = (float)ow / pw;
    sh = (float)(oh - bh) / ph;
    scale = sw < sh ? sw : sh;
    if (scale < 0.05f)
        scale = 0.05f;
    ox = (int)((ow - pw * scale) / 2);
    oy = bh + (int)((oh - bh - ph * scale) / 2);
}

/* Size the window for the skin at scale s, menu bar included. */
static void size_window(float s)
{
    int ww, wh, ow, oh, w, h;

    set_font(s);
    w = (int)(pw * s + 0.5f);
    h = (int)(ph * s + 0.5f) + menu_bar_height();
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    if (ow > 0 && oh > 0) {
        w = w * ww / ow;
        h = h * wh / oh;
    }
    SDL_SetWindowSize(win, w, h);
}

/* The scale at which one screen pixel is v output pixels. */
static float view_scale(int v, int screen_w)
{
    return screen_w > 0 ? (float)(v * FB_W) / screen_w : 1;
}

static int load_skin(const char *path)
{
    struct skin s;
    SDL_Texture *p, *pr;

    if (skin_load(path, &s) < 0 || !(p = load_texture(s.picture)))
        return -1;
    pr = load_texture(s.pressed);
    if (pic)
        SDL_DestroyTexture(pic);
    if (pressed)
        SDL_DestroyTexture(pressed);
    pic = p;
    pressed = pr;
    skin = s;
    SDL_QueryTexture(pic, NULL, NULL, &pw, &ph);
    return 0;
}

/* The size of a skin's picture, before there is a renderer: the window
   is made at its final size (the offscreen driver of the tests does not
   follow a later resize). */
static int skin_size(const char *path)
{
    char file[PATH_MAX];
    struct skin s;
    SDL_Surface *p;

    if (skin_load(path, &s) < 0)
        return -1;
    snprintf(file, sizeof(file), "images/%s", s.picture);
    if (!(p = IMG_Load(file))) {
        logmsg("cannot load %s: %s", file, IMG_GetError());
        return -1;
    }
    pw = p->w;
    ph = p->h;
    skin.screen_w = s.screen_w;     /* for the first view's scale */
    SDL_FreeSurface(p);
    return 0;
}

/* Skins > ...: the installation's skins/ folder, sorted. */
#define MAX_SKINS 16
static char *skin_files[MAX_SKINS];
static int n_skins, cur_skin = -1;

static const char *base_name(const char *path)
{
    return strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
}

static void list_skins(const char *current)
{
    glob_t g;
    size_t i;

    if (glob("skins/*.primeskin", 0, NULL, &g) != 0)
        return;
    for (i = 0; i < g.gl_pathc && n_skins < MAX_SKINS; i++) {
        if (!strcmp(base_name(g.gl_pathv[i]), base_name(current)))
            cur_skin = n_skins;
        skin_files[n_skins++] = strdup(g.gl_pathv[i]);
    }
    globfree(&g);
}

/* "2_Prime_compact_L.primeskin" is shown as "Prime compact L"; our two
   drawn keyboards (scripts/clavier.py) by their name in the menus'
   language. */
static char *skin_title(const char *path)
{
    const char *b = base_name(path);
    char *t, *p;

    if (!strcmp(b, "Clavier_portrait.primeskin"))
        return front_label(T_SKIN_PORTRAIT);
    if (!strcmp(b, "Clavier_paysage.primeskin"))
        return front_label(T_SKIN_LANDSCAPE);
    if (b[0] >= '0' && b[0] <= '9' && b[1] == '_')
        b += 2;
    t = strdup(b);
    if ((p = strrchr(t, '.')))
        *p = 0;
    for (p = t; *p; p++)
        if (*p == '_')
            *p = ' ';
    return t;
}

/* ---- the VM -------------------------------------------------------------- */

/* The frame buffer's offset in the DDR file, or -1 while the LCDIF stops.
   The firmware addresses DDR through its 0x90000000 alias. */
static long frame_offset(void)
{
    const char *r = qtest("readl 0x%x\n", LCDIF_CTRL);
    unsigned long ctrl, buf;

    if (!r || sscanf(r, "OK %lx", &ctrl) != 1 || !(ctrl & 1))
        return -1;
    r = qtest("readl 0x%x\n", LCDIF_CUR_BUF);
    if (!r || sscanf(r, "OK %lx", &buf) != 1)
        return -1;
    buf = (buf - 0x80000000u) & (DDR_BYTES - 1);
    return buf + FB_W * FB_H * 4 <= DDR_BYTES ? (long)buf : -1;
}

int front_screen(uint32_t *out)
{
    long fb = off ? -1 : frame_offset();

    if (fb < 0)
        return -1;
    memcpy(out, ddr + fb, FB_W * FB_H * 4);
    return 0;
}

/* "running", "shutdown"... from query-status, or NULL if QEMU is gone. */
static const char *vm_status(void)
{
    static char reply[512];
    char *p;

    if (qmp("{\"execute\":\"query-status\"}\n", reply, sizeof(reply)) < 0)
        return NULL;
    p = strstr(reply, "\"status\": \"");
    return p ? p + 11 : "";
}

/* Power the calculator off: Shift held in the matrix while On is held
   1.2 s on the SNVS; the firmware saves its state in the NAND, then QEMU
   reports "shutdown" (-no-shutdown). Measured with prime_emu_apk
   (2026-11-27, firmware 2026-09-09): Shift tapped then On, or On held 0.1
   or 0.3 s, do nothing; with this sequence, off in about 1.3 s, and the
   history survives a cold start (lost without it). Sequence of Lefony-OS's
   probe-prime-hp-handoff.py --power-off. A second try if a busy program
   held the first. 1 when off. */
#define OFF_HOLD_MS 1200
static int power_off(void)
{
    const char *st;
    int t, k;

    for (t = 0; t < 2; t++) {
        if (!(st = vm_status()))
            return 0;
        if (!strncmp(st, "shutdown", 8))
            return 1;
        if (strncmp(st, "running", 7))
            qmp("{\"execute\":\"cont\"}\n", NULL, 0);
        matrix_key(KEY_SHIFT, 1);
        SDL_Delay(150);
        matrix_key(KEY_ON, 1);
        SDL_Delay(OFF_HOLD_MS);
        matrix_key(KEY_ON, 0);
        SDL_Delay(150);
        matrix_key(KEY_SHIFT, 0);
        for (k = 0; k < 40; k++) {
            SDL_Delay(100);
            if (!(st = vm_status()))
                return 0;
            if (!strncmp(st, "shutdown", 8))
                return 1;
        }
    }
    logmsg("the calculator does not power off");
    return 0;
}

/* ---- menus --------------------------------------------------------------- */

/* Calculator > Language, in the order of HP's own list. */
static const struct { int code; const char *name; const char *doc; } languages[] = {
    { LANG_EN, "English", "EN" }, { LANG_FR, "Français", "FR" },
};

static struct menu bar, m_calc, m_lang, m_edit, m_skins, m_help, m_context;
static struct menu *const top[] = { &m_calc, &m_edit, &m_skins, &m_help };
static int language = LANG_EN, can_reset;
static const char *update_file;     /* where prime.sh reads the chosen firmware */
static const char *firmware_version = "2026-09-09";

static void item(struct menu *m, int id, const char *shortcut, int action,
                 int enabled, int checked, struct menu *sub)
{
    char *t = front_label(id);

    menu_add(m, t, shortcut, action, enabled, checked, sub);
    free(t);
}

static void separator(struct menu *m)
{
    menu_add(m, NULL, NULL, ACT_NONE, 0, -1, NULL);
}

/* The menus of HP's emulator (prime-emu's docs/CARTOGRAPHIE.md). Copy (the
   view as text, a service of HP's emulator core) and Preferences are shown
   but not available; Reset needs the NAND as installed, Check for Update
   prime.sh's --update. */
static void build_menus(void)
{
    struct menu *all[] = { &bar, &m_calc, &m_lang, &m_edit, &m_skins,
                           &m_help, &m_context };
    static const int top_id[] = { 0x2da, 5, 0x2d9, 0x614 };
    unsigned i;
    char *t;

    for (i = 0; i < sizeof(all) / sizeof(all[0]); i++)
        menu_clear(all[i]);
    labels_language(language);

    item(&m_calc, 0x2db, NULL, ACT_TITLE, 1, title_hidden, NULL);
    separator(&m_calc);
    item(&m_calc, 0x11, NULL, ACT_RESET, can_reset, -1, NULL);
    separator(&m_calc);
    if (welcome)
        item(&m_calc, T_INSTALL, NULL, ACT_UPDATE, update_file != NULL, -1,
             NULL);
    else
        item(&m_calc, 0x240, NULL, ACT_UPDATE, update_file != NULL, -1, NULL);
    item(&m_calc, 0xc3b, NULL, ACT_NONE, 1, -1, &m_lang);
    separator(&m_calc);
    item(&m_calc, 0x206, "Ctrl+Q", ACT_EXIT, 1, -1, NULL);
    for (i = 0; i < sizeof(languages) / sizeof(languages[0]); i++)
        menu_add(&m_lang, languages[i].name, NULL,
                 ACT_LANG + languages[i].code, 1,
                 languages[i].code == language, NULL);

    item(&m_edit, 0xe, "Ctrl+C", ACT_COPY, 0, -1, NULL);
    item(&m_edit, 0x29, "Ctrl+V", ACT_PASTE, 1, -1, NULL);
    separator(&m_edit);
    item(&m_edit, 0x269, NULL, ACT_SHOT, 1, -1, NULL);
    separator(&m_edit);
    item(&m_edit, 0x217, NULL, ACT_PREFS, 0, -1, NULL);

    for (i = 0; i < (unsigned)n_skins; i++) {
        t = skin_title(skin_files[i]);
        menu_add(&m_skins, t, NULL, ACT_SKIN + (int)i, 1, (int)i == cur_skin,
                 NULL);
        free(t);
    }
    separator(&m_skins);
    item(&m_skins, T_VIEW1, NULL, ACT_VIEW1, 1, view == 1, NULL);
    item(&m_skins, T_VIEW2, NULL, ACT_VIEW2, 1, view == 2, NULL);

    item(&m_help, 0x2d8, NULL, ACT_HELP_QUICK, 1, -1, NULL);
    item(&m_help, 0x2d7, NULL, ACT_HELP_USER, 1, -1, NULL);
    separator(&m_help);
    item(&m_help, T_HELP_EMU, NULL, ACT_HELP_EMU, 1, -1, NULL);
    item(&m_help, 0x1e6c, NULL, ACT_HELP_DS, 1, -1, NULL);
    separator(&m_help);
    item(&m_help, 0x232, NULL, ACT_WEB, 1, -1, NULL);
    separator(&m_help);
    item(&m_help, T_ABOUT_MENU, NULL, ACT_ABOUT, 1, -1, NULL);

    for (i = 0; i < 4; i++) {
        item(&bar, top_id[i], NULL, ACT_NONE, 1, -1, top[i]);
        item(&m_context, top_id[i], NULL, ACT_NONE, 1, -1, top[i]);
    }
    menu_set_bar(&bar, !title_hidden);
}

/* ---- actions ------------------------------------------------------------- */

/* SDL's message box on X11 never wraps: a long line went past the
   screen's edge (the About text on 1600 pixels, a script's message).
   Lines are broken at a space past WRAP_COLS characters (UTF-8
   continuation bytes not counted). malloc'd, NULL if out of memory. */
#define WRAP_COLS 64

static char *wrapped(const char *text)
{
    size_t n = strlen(text), i, space = (size_t)-1;
    char *out = malloc(n + 1);
    int cols = 0;

    if (!out)
        return NULL;
    memcpy(out, text, n + 1);
    for (i = 0; i < n; i++) {
        if (out[i] == '\n') {
            space = (size_t)-1;
            cols = 0;
            continue;
        }
        if (out[i] == ' ')
            space = i;
        if (((unsigned char)out[i] & 0xc0) != 0x80)
            cols++;
        if (cols > WRAP_COLS && space != (size_t)-1) {
            out[space] = '\n';
            i = space;          /* counted again from the new line */
            space = (size_t)-1;
            cols = 0;
        }
    }
    return out;
}

static void message(const char *title, const char *text)
{
    char *w = wrapped(text);

    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title,
                             w ? w : text, win);
    free(w);
}

static int confirm(const char *title, const char *text)
{
    char *yes = front_label(0x2a8), *no = front_label(0x2a9);
    SDL_MessageBoxButtonData b[] = {
        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, yes },
        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, no },
    };
    char *w = wrapped(text);
    SDL_MessageBoxData d = { SDL_MESSAGEBOX_WARNING, win, title,
                             w ? w : text, 2, b, NULL };
    int r = 0;

    if (SDL_ShowMessageBox(&d, &r) < 0)
        r = 0;
    free(w);
    free(yes);
    free(no);
    return r == 1;
}

/* Start a program without waiting for it (xdg-open). */
static void spawn(const char *prog, const char *arg)
{
    pid_t pid = fork();

    if (pid == 0) {
        if (fork() == 0) {
            execlp(prog, prog, arg, (char *)NULL);
            _exit(127);
        }
        _exit(0);
    }
    if (pid > 0)
        waitpid(pid, NULL, 0);
}

/* Help > ...: docs/<prefix><language>_*.pdf, as HP's emulator looks it
   up, in English when the language has none. */
static void open_doc(const char *prefix)
{
    const char *code = "EN";
    char pat[256], real[PATH_MAX], *t;
    unsigned i;
    glob_t g;
    int k;

    for (i = 0; i < sizeof(languages) / sizeof(languages[0]); i++)
        if (languages[i].code == language)
            code = languages[i].doc;
    for (k = 0; k < 2; k++) {
        snprintf(pat, sizeof(pat), "docs/%s%s_*.pdf", prefix,
                 k == 0 ? code : "EN");
        if (glob(pat, 0, NULL, &g) == 0) {
            if (realpath(g.gl_pathv[g.gl_pathc - 1], real))
                spawn("xdg-open", real);
            globfree(&g);
            return;
        }
    }
    t = front_label(T_NOT_FOUND);
    message(t, pat);
    free(t);
}

/* Edit > Paste: the clipboard typed on the keys, as the PC keyboard types
   (on_text); a line break is Enter. */
static void paste(void)
{
    char *t = SDL_HasClipboardText() ? SDL_GetClipboardText() : NULL;
    const unsigned char *u = (const unsigned char *)t;
    char c[5];
    int n;

    while (u && *u) {
        n = *u < 0x80 ? 1 : (*u & 0xE0) == 0xC0 ? 2
            : (*u & 0xF0) == 0xE0 ? 3 : 4;
        if (strnlen((const char *)u, n) < (size_t)n)
            break;
        if (*u == '\n') {
            push(KEY_ENTER, 1);
            push(KEY_ENTER, 0);
        } else if (*u != '\r') {
            memcpy(c, u, n);
            c[n] = 0;
            on_text(&skin, c);
        }
        u += n;
    }
    SDL_free(t);
}

/* Calculator > Hide title bar: no frame and no menu bar; the right click
   off the screen still opens the menus, and the skin moves the window. */
static void toggle_title(void)
{
    float s = scale;

    title_hidden = !title_hidden;
    conf_set_int("HideTitleBar", title_hidden);
    SDL_SetWindowBordered(win, title_hidden ? SDL_FALSE : SDL_TRUE);
    build_menus();
    size_window(s);
}

static SDL_HitTestResult hit_test(SDL_Window *w, const SDL_Point *p,
                                  void *data)
{
    int x = p->x, y = p->y, sx, sy;

    (void)w;
    (void)data;
    if (!title_hidden || menu_is_open())
        return SDL_HITTEST_NORMAL;
    to_output(&x, &y);
    to_skin(x, y, &sx, &sy);
    if ((sx >= skin.screen_x && sx < skin.screen_x + skin.screen_w
         && sy >= skin.screen_y && sy < skin.screen_y + skin.screen_h)
        || skin_key_at(&skin, sx, sy))
        return SDL_HITTEST_NORMAL;
    return SDL_HITTEST_DRAGGABLE;
}

static void choose_skin(int i)
{
    float s = scale;

    if (i < 0 || i >= n_skins || load_skin(skin_files[i]) < 0)
        return;
    cur_skin = i;
    conf_set_str("Skin", base_name(skin_files[i]));
    build_menus();
    size_window(view ? view_scale(view, skin.screen_w) : s);
}

/* Skins > 1:1 view, 2:1 view: one screen pixel on v pixels of the PC. */
static void choose_view(int v)
{
    view = v;
    conf_set_int("View", v);
    build_menus();
    size_window(view_scale(v, skin.screen_w));
}

/* Ask, then leave SOURCE in update_file for prime.sh: EXIT_UPDATE, else 0.
   The check itself is HP's: the update program in the VM refuses a package
   whose signature fails, without writing the NAND (scripts/passe.sh). */
static int update_from(const char *source)
{
    char *t = front_label(welcome ? T_INSTALL : 0x240),
         *q = front_label(welcome ? T_NEW : T_UPDATE), text[PATH_MAX + 512];
    FILE *f;
    int yes;

    snprintf(text, sizeof(text), "%s\n\n%s", q, source);
    yes = confirm(t, text);
    free(t);
    free(q);
    if (!yes)
        return 0;
    f = fopen(update_file, "w");
    if (!f)
        return 0;
    fputs(source, f);
    fclose(f);
    return EXIT_UPDATE;
}

/* Calculator > Check for Update: there is no server to ask, only a firmware
   the user already has. */
static int choose_update(void)
{
    char *t = front_label(T_FIRMWARE), *f = front_label(T_FILTER),
         start[PATH_MAX], paths[PATH_MAX * 2];
    int r;

    desktop_user_dir("DOWNLOAD", start, sizeof(start));
    r = desktop_open_files(t, f, start, paths, sizeof(paths));
    free(t);
    free(f);
    if (r <= 0)
        return 0;
    paths[strcspn(paths, "\n")] = 0;
    return update_from(paths);
}

/* Run a menu action: 0 to go on, 1 to quit, EXIT_RESET for Reset,
   EXIT_UPDATE for a firmware to install. */
static int do_action(int a)
{
    char *t, *u, about[1024];

    switch (a) {
    case ACT_TITLE: toggle_title(); break;
    case ACT_RESET:
        t = front_label(0x11);
        u = front_label(0x632);
        a = can_reset && confirm(t, u);
        free(t);
        free(u);
        return a ? EXIT_RESET : 0;
    case ACT_UPDATE: return update_file ? choose_update() : 0;
    case ACT_EXIT: return 1;
    case ACT_VIEW1: choose_view(1); break;
    case ACT_VIEW2: choose_view(2); break;
    case ACT_PASTE: paste(); break;
    case ACT_SHOT: capture_open(font_px); break;
    case ACT_HELP_EMU: open_doc("Emulator_Help_"); break;
    case ACT_HELP_QUICK: open_doc("Quick_Start_Guide_"); break;
    case ACT_HELP_USER: open_doc("User_Guide_"); break;
    case ACT_HELP_DS: open_doc("Datastreamer_"); break;
    case ACT_WEB: spawn("xdg-open", "http://hpcalcs.com"); break;
    case ACT_ABOUT:
        t = front_label(0x230);
        u = front_label(T_ABOUT);
        snprintf(about, sizeof(about), "HP Prime G2, firmware %s\n"
                 "Emu_G2_Linux " EMU_VERSION ": %s", firmware_version, u);
        message(t, about);
        free(t);
        free(u);
        break;
    default:
        if (a >= ACT_SKIN)
            choose_skin(a - ACT_SKIN);
        else if (a >= ACT_LANG) {
            language = a - ACT_LANG;
            conf_set_int("Language", language);
            build_menus();
        }
    }
    return 0;
}

/* The menus' language when none is saved: the desktop's. */
static int language_from_env(void)
{
    const char *l = getenv("LC_ALL");

    if (!l || !l[0])
        l = getenv("LANG");
    return l && !strncmp(l, "fr", 2) ? LANG_FR : LANG_EN;
}

/* ---- files dropped on the window ----------------------------------------- */

#define MAX_DROPS 32
static char *drops[MAX_DROPS];
static int n_drops;
static char envoi[PATH_MAX];        /* prime-arm-envoi, next to this program */
static pid_t envoi_pid = -1;
static int envoi_err = -1;          /* its stderr */
static char envoi_out[1024];
static size_t envoi_len;

static void drop_file(const char *path)
{
    if (n_drops < MAX_DROPS)
        drops[n_drops++] = strdup(path);
}

/* 1 if the file's name ends with `ext`, case ignored. */
static int has_ext(const char *path, const char *ext)
{
    size_t n = strlen(path), m = strlen(ext);

    return n > m && !strcasecmp(path + n - m, ext);
}

/* 1 if a zip holds an HPPrime_OS.img: its name is in the first entry's
   header or in the central directory, at the end. */
static int zip_has_firmware(const char *path)
{
    static const char name[] = "HPPrime_OS.img";
    char *buf = malloc(65536);
    FILE *f = fopen(path, "rb");
    size_t n;
    int found = 0, k;

    for (k = 0; buf && f && k < 2 && !found; k++) {
        if (k == 1 && fseek(f, -65536, SEEK_END) < 0)
            rewind(f);          /* a small zip: read it whole */
        n = fread(buf, 1, 65536, f);
        found = memmem(buf, n, name, sizeof(name) - 1) != NULL;
    }
    if (f)
        fclose(f);
    free(buf);
    return found;
}

/* The one thing dropped, when it is a firmware and not a file for the
   calculator: an .img, or a zip that holds HPPrime_OS.img, whatever its
   name (a browser may have renamed HP's). */
static const char *dropped_firmware(void)
{
    if (n_drops != 1 || !update_file)
        return NULL;
    return has_ext(drops[0], ".img")
           || (has_ext(drops[0], ".zip") && zip_has_firmware(drops[0]))
           ? drops[0] : NULL;
}

/* Start sending what was dropped, unless a sending is under way. */
static void send_drops(void)
{
    char *args[MAX_DROPS + 2];
    int p[2], i;

    if (n_drops && !envoi[0]) {
        /* no prime-arm-envoi, or no USB link */
        char *t = front_label(T_NO_USB);

        for (i = 0; i < n_drops; i++)
            free(drops[i]);
        n_drops = 0;
        message("Emu_G2_Linux", t);
        free(t);
        return;
    }
    if (envoi_pid > 0 || !n_drops || pipe2(p, O_CLOEXEC) < 0)
        return;
    args[0] = envoi;
    for (i = 0; i < n_drops; i++)
        args[i + 1] = drops[i];
    args[n_drops + 1] = NULL;
    envoi_pid = fork();
    if (envoi_pid == 0) {
        dup2(p[1], 2);
        execv(envoi, args);
        _exit(127);
    }
    close(p[1]);
    envoi_err = p[0];
    fcntl(envoi_err, F_SETFL, O_NONBLOCK);
    envoi_len = 0;
    for (i = 0; i < n_drops; i++)
        free(drops[i]);
    n_drops = 0;
}

/* A sending that ended: its last line when it failed, then the next. */
static void watch_send(void)
{
    char buf[256], *line, *p;
    ssize_t r;
    int st;

    if (envoi_pid <= 0)
        return;
    while ((r = read(envoi_err, buf, sizeof(buf))) > 0) {
        if (envoi_len + (size_t)r >= sizeof(envoi_out))
            envoi_len = 0;      /* only the end matters */
        memcpy(envoi_out + envoi_len, buf, (size_t)r);
        envoi_len += (size_t)r;
    }
    if (waitpid(envoi_pid, &st, WNOHANG) != envoi_pid)
        return;
    close(envoi_err);
    envoi_pid = -1;
    if (!WIFEXITED(st) || WEXITSTATUS(st)) {
        envoi_out[envoi_len] = 0;
        while (envoi_len && envoi_out[envoi_len - 1] == '\n')
            envoi_out[--envoi_len] = 0;
        line = strrchr(envoi_out, '\n') ? strrchr(envoi_out, '\n') + 1
                                         : envoi_out;
        if ((p = strstr(line, ": ")))
            line = p + 2;
        p = front_label(T_SEND_FAILED);
        logmsg("envoi : %s", line[0] ? line : p);
        message("Emu_G2_Linux", line[0] ? line : p);
        free(p);
    }
    send_drops();
}

/* ---- main loop ----------------------------------------------------------- */

/* ---- control socket ------------------------------------------------------ */

/* ctl.sock in the run's folder, for a program that drives the calculator:
   QMP takes one client, and this window holds it. One client at a time,
   one command per line, answered "OK" or "ERR ...". The same paths as the
   window's mouse and keys:
     down X Y | move X Y | up      a touch, screen pixels (0..319, 0..239)
     key CODE...                   GETKEY codes 0..50, typed (press, release)
     press CODE | release CODE     one switch of the matrix
     text STRING                   characters, through the skin's bindings
     busy                          "OK n": typed switch changes still queued */
static int ctl_listen = -1, ctl_fd = -1;
static char ctl_buf[512];
static size_t ctl_len;

static void ctl_open(const char *dir)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };

    snprintf(a.sun_path, sizeof(a.sun_path), "%s/ctl.sock", dir);
    unlink(a.sun_path);
    ctl_listen = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (ctl_listen < 0 || bind(ctl_listen, (struct sockaddr *)&a, sizeof(a)) < 0
        || listen(ctl_listen, 1) < 0) {
        logmsg("%s: %s", a.sun_path, strerror(errno));
        if (ctl_listen >= 0)
            close(ctl_listen);
        ctl_listen = -1;
    }
}

static void ctl_reply(const char *fmt, ...)
{
    char line[128];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n > (int)sizeof(line) - 2)
        n = sizeof(line) - 2;
    line[n++] = '\n';
    if (write(ctl_fd, line, n) != n) {
        close(ctl_fd);
        ctl_fd = -1;
        ctl_len = 0;
    }
}

static int ctl_point(char *s, int *x, int *y)
{
    return s && sscanf(s, "%d %d", x, y) == 2
        && *x >= 0 && *x < FB_W && *y >= 0 && *y < FB_H;
}

static void ctl_command(char *line)
{
    char *arg = line + strcspn(line, " ");
    int x, y, code, n = 0;

    if (*arg)
        *arg++ = 0;
    if (!strcmp(line, "down") || !strcmp(line, "move")) {
        if (!ctl_point(arg, &x, &y))
            { ctl_reply("ERR X Y: 0..%d 0..%d", FB_W - 1, FB_H - 1); return; }
        touch(x, y, line[0] == 'd' ? TOUCH_DOWN : TOUCH_MOVE);
    } else if (!strcmp(line, "up")) {
        touch(0, 0, TOUCH_UP);
    } else if (!strcmp(line, "key")) {
        char *w, *end;

        for (w = strtok(arg, " "); w; w = strtok(NULL, " "), n++) {
            code = (int)strtol(w, &end, 0);
            if (*end || code < 0 || code > 50)
                { ctl_reply("ERR code %s: 0..50", w); return; }
            push(code, 1);
            push(code, 0);
        }
        if (!n)
            { ctl_reply("ERR key CODE..."); return; }
    } else if (!strcmp(line, "press") || !strcmp(line, "release")) {
        char *end;

        code = (int)strtol(arg, &end, 0);
        if (!*arg || *end || code < 0 || code > 50)
            { ctl_reply("ERR code: 0..50"); return; }
        matrix_key(code, line[0] == 'p');
    } else if (!strcmp(line, "text")) {
        const unsigned char *u = (const unsigned char *)arg;

        while (*u) {
            on_text(&skin, (const char *)u);
            u += *u < 0x80 ? 1 : (*u & 0xE0) == 0xC0 ? 2
               : (*u & 0xF0) == 0xE0 ? 3 : 4;
        }
    } else if (!strcmp(line, "busy")) {
        { ctl_reply("OK %d", q_len); return; }
    } else {
        { ctl_reply("ERR down|move|up|key|press|release|text|busy"); return; }
    }
    ctl_reply("OK");
}

static void ctl_poll(void)
{
    ssize_t n;
    char *nl;

    if (ctl_fd < 0 && ctl_listen >= 0)
        ctl_fd = accept4(ctl_listen, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (ctl_fd < 0)
        return;
    n = read(ctl_fd, ctl_buf + ctl_len, sizeof(ctl_buf) - 1 - ctl_len);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        close(ctl_fd);
        ctl_fd = -1;
        ctl_len = 0;
        return;
    }
    if (n > 0)
        ctl_len += n;
    ctl_buf[ctl_len] = 0;
    while (ctl_fd >= 0 && (nl = strchr(ctl_buf, '\n'))) {
        size_t used = nl - ctl_buf + 1;

        *nl = 0;
        if (nl > ctl_buf && nl[-1] == '\r')
            nl[-1] = 0;
        ctl_command(ctl_buf);
        memmove(ctl_buf, ctl_buf + used, ctl_len - used + 1);
        ctl_len -= used;
    }
    if (ctl_len == sizeof(ctl_buf) - 1) {     /* a line too long */
        ctl_reply("ERR line too long");
        ctl_len = 0;
    }
}

/* One line of the welcome screen, centered at *y, then *y below it. */
static void welcome_line(SDL_Surface *s, TTF_Font *f, const char *line,
                         SDL_Color c, int *y)
{
    SDL_Surface *t = f && line[0] ? TTF_RenderUTF8_Blended(f, line, c) : NULL;

    if (t) {
        SDL_Rect r = { (FB_W - t->w) / 2, *y, t->w, t->h };

        SDL_BlitSurface(t, NULL, s, &r);
        SDL_FreeSurface(t);
    }
    *y += line[0] ? 18 : 8;
}

/* --welcome: the calculator's screen tells what to do, in the menus'
   typeface, drawn at the screen's own 320 x 240. */
static void draw_welcome(SDL_Texture *lcd)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, FB_W, FB_H, 32,
                                                    SDL_PIXELFORMAT_ARGB8888);
    TTF_Font *f = TTF_OpenFont(front_font_path(), 14);
    SDL_Color white = { 255, 255, 255, 255 }, blue = { 111, 179, 255, 255 };
    char *text = front_label(T_WELCOME), *line = text, *next;
    int y = 18;

    if (!s) {
        free(text);
        return;
    }
    SDL_FillRect(s, NULL, 0xff000000);
    /* the title, then the text's lines; an empty line is a smaller gap */
    welcome_line(s, f, "Emu_G2_Linux", blue, &y);
    y += 8;
    while (f && line) {
        next = strchr(line, '\n');
        if (next)
            *next = 0;
        welcome_line(s, f, line, white, &y);
        line = next ? next + 1 : NULL;
    }
    if (f)
        TTF_CloseFont(f);
    free(text);
    SDL_UpdateTexture(lcd, NULL, s->pixels, s->pitch);
    SDL_FreeSurface(s);
}

static void usage(void)
{
    die("usage: prime-arm-front {--run DIR --shm FILE | --welcome} [--hp DIR] "
        "[--skin FILE.primeskin] [--zoom N] [--conf FILE] "
        "[--reset] [--update FILE] [--firmware VERSION] [--message TEXT] "
        "[--shot FILE.bmp --seconds N [--click X Y] [--screen FILE.bmp]] "
        "[--drop FILE]");
}

int main(int argc, char **argv)
{
    const char *run = NULL, *shm = NULL, *skin_name = NULL;
    const char *hp = ".", *shot = NULL;     /* --hp: skins/, images/ */
    const char *shot_screen = NULL;
    const char *conf_file = NULL, *announce = NULL;
    uint32_t shot_at = 0;
    float zoom = 0;      /* 0: the saved view's (Skins > 1:1, 2:1) */
    char path[PATH_MAX];
    SDL_Texture *lcd;
    SDL_Rect r;
    uint32_t next_screen = 0, next_status = 0, now;
    int fd, i, touching = 0, two = 0, mouse_key = -1, sx, sy, a, ow, oh;
    int pending = ACT_NONE;     /* run once the closed menu is redrawn */
    int status = 0, click_x = -1, click_y = -1;
    int gone = 0;               /* QEMU has ended */
    char *t, *p;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--reset")) {
            can_reset = 1;
            continue;
        }
        if (!strcmp(argv[i], "--welcome")) {
            welcome = 1;
            continue;
        }
        if (i + 1 >= argc)
            usage();
        if (!strcmp(argv[i], "--run"))
            run = argv[++i];
        else if (!strcmp(argv[i], "--shm"))
            shm = argv[++i];
        else if (!strcmp(argv[i], "--hp"))
            hp = argv[++i];
        else if (!strcmp(argv[i], "--skin"))
            skin_name = argv[++i];
        else if (!strcmp(argv[i], "--zoom"))
            zoom = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--conf"))
            conf_file = argv[++i];
        else if (!strcmp(argv[i], "--update"))
            update_file = argv[++i];
        else if (!strcmp(argv[i], "--firmware")) {
            if (argv[++i][0])
                firmware_version = argv[i];
        } else if (!strcmp(argv[i], "--message")) {
            if (argv[++i][0])
                announce = argv[i];
        }
        else if (!strcmp(argv[i], "--shot"))
            shot = argv[++i];
        else if (!strcmp(argv[i], "--screen"))
            shot_screen = argv[++i];
        else if (!strcmp(argv[i], "--seconds"))
            shot_at = (uint32_t)atoi(argv[++i]) * 1000;
        else if (!strcmp(argv[i], "--drop"))
            drop_file(argv[++i]);   /* tests: as if dropped at start */
        else if (!strcmp(argv[i], "--click") && i + 2 < argc) {
            /* tests: a click at (X, Y) output pixels before the shot */
            click_x = atoi(argv[++i]);
            click_y = atoi(argv[++i]);
        } else
            usage();
    }
    if (!welcome && (!run || !shm))
        usage();
    if (conf_file)
        conf_load(conf_file);
    language = conf_get_int("Language", language_from_env());
    if (language != LANG_EN && language != LANG_FR)
        language = LANG_EN;
    title_hidden = conf_get_int("HideTitleBar", 0) != 0;
    view = conf_get_int("View", 2);
    if (view != 1 && view != 2)
        view = 2;
    if (!skin_name)
        skin_name = conf_get_str("Skin", "Clavier_portrait.primeskin");

    if (!welcome) {
        fd = open(shm, O_RDONLY);
        if (fd < 0)
            die("cannot open %s: %s", shm, strerror(errno));
        ddr = mmap(NULL, DDR_BYTES, PROT_READ, MAP_SHARED, fd, 0);
        if (ddr == MAP_FAILED)
            die("cannot map %s: %s", shm, strerror(errno));
        qtest_fd = connect_unix(run, "qtest.sock");
        qtest_in = fdopen(dup(qtest_fd), "r");
        qmp_fd = connect_unix(run, "qmp.sock");
        qmp_in = fdopen(dup(qmp_fd), "r");
        if (!fgets(path, sizeof(path), qmp_in))
            die("no QMP greeting");
        qmp("{\"execute\":\"qmp_capabilities\"}\n", NULL, 0);
        ctl_open(run);
    }

    /* prime-arm-envoi is built next to this program */
    {
        ssize_t n = readlink("/proc/self/exe", envoi, sizeof(envoi) - 20);

        if (n > 0 && strrchr(envoi, '/')) {
            envoi[n] = 0;
            strcpy(strrchr(envoi, '/') + 1, "prime-arm-envoi");
            /* none, or no USB link (EMU_G2_LINUX_USB=off: the AppImage
               without its gadget) */
            if (access(envoi, X_OK) != 0
                || (getenv("EMU_G2_LINUX_USB")
                    && !strcmp(getenv("EMU_G2_LINUX_USB"), "off")))
                envoi[0] = 0;
        } else {
            envoi[0] = 0;
        }
    }
    /* skins/, images/ (scripts/clavier.py), docs/ if HP's emulator is
       installed: from the folder --hp, as HP's emulator from its own */
    if (shot && shot[0] != '/') {
        char *abs = malloc(PATH_MAX);

        if (!abs || !getcwd(abs, PATH_MAX))
            die("getcwd: %s", strerror(errno));
        strncat(abs, "/", PATH_MAX - strlen(abs) - 1);
        strncat(abs, shot, PATH_MAX - strlen(abs) - 1);
        shot = abs;
    }
    if (chdir(hp) < 0)
        die("cannot enter %s: %s", hp, strerror(errno));
    if (SDL_Init(SDL_INIT_VIDEO) < 0)
        die("SDL: %s", SDL_GetError());
    IMG_Init(IMG_INIT_PNG);
    if (TTF_Init() < 0)
        logmsg("SDL_ttf: %s", TTF_GetError());
    snprintf(path, sizeof(path), "skins/%s", skin_name);
    if (skin_size(path) < 0)
        return 1;
    list_skins(path);
    if (zoom <= 0)
        zoom = view_scale(view, skin.screen_w);
    else
        view = 0;               /* --zoom N: neither view */
    set_font(zoom);
    build_menus();
    win = SDL_CreateWindow("Emu_G2_Linux",
                           SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           (int)(pw * zoom + 0.5f),
                           (int)(ph * zoom + 0.5f) + menu_bar_height(),
                           SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
                           | (title_hidden ? SDL_WINDOW_BORDERLESS : 0));
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!win || !ren)
        die("SDL: %s", SDL_GetError());
    menu_setup(ren, font);
    if (load_skin(path) < 0)
        return 1;
    SDL_SetWindowHitTest(win, hit_test, NULL);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    lcd = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                            SDL_TEXTUREACCESS_STREAMING, FB_W, FB_H);
    SDL_StartTextInput();
    if (welcome)
        draw_welcome(lcd);
    if (announce)
        message("Emu_G2_Linux", announce);
    if (welcome && !shot)
        pending = ACT_UPDATE;   /* the chooser, once the window is drawn */
    else
        send_drops();

    for (;;) {
        SDL_Event e;
        int got, x, y;

        now = SDL_GetTicks();
        got = SDL_WaitEventTimeout(&e, next_screen > now ? next_screen - now : 1);
        layout();
        for (; got; got = SDL_PollEvent(&e)) {
            if (capture_event(&e))
                continue;
            switch (e.type) {
            case SDL_QUIT:
                goto out;
            case SDL_WINDOWEVENT:
                /* with the capture window open, closing this one sends
                   no SDL_QUIT */
                if (e.window.event == SDL_WINDOWEVENT_CLOSE)
                    goto out;
                break;
            case SDL_KEYDOWN:
            case SDL_KEYUP:
                if (menu_is_open()) {
                    if (e.key.keysym.sym == SDLK_ESCAPE)
                        menu_close();
                    break;
                }
                a = on_key(&skin, &e.key);
                if (a != ACT_NONE)
                    pending = a;
                break;
            case SDL_TEXTINPUT:
                if (!menu_is_open())
                    on_text(&skin, e.text.text);
                break;
            case SDL_DROPFILE:
                drop_file(e.drop.file);
                SDL_free(e.drop.file);
                break;
            case SDL_DROPCOMPLETE:
                if (dropped_firmware()) {
                    status = update_from(drops[0]);
                    free(drops[0]);
                    n_drops = 0;
                    if (status)
                        goto out;
                    break;
                }
                if (welcome) {
                    for (i = 0; i < n_drops; i++)
                        free(drops[i]);
                    n_drops = 0;
                    t = front_label(T_WELCOME);
                    for (p = t; (p = strchr(p, '\n')); p++)
                        *p = ' ';
                    message("Emu_G2_Linux", t);
                    free(t);
                    break;
                }
                send_drops();
                break;
            case SDL_MOUSEBUTTONDOWN:
                x = e.button.x;
                y = e.button.y;
                to_output(&x, &y);
                if (touching || two || mouse_key >= 0 || pinch.dir)
                    break;
                if (menu_mouse(e.type, x, y, &a)) {
                    if (a != ACT_NONE)
                        pending = a;
                    break;
                }
                if (e.button.button == SDL_BUTTON_RIGHT) {
                    /* on the screen, two fingers; elsewhere, the menus */
                    if (to_screen(x, y, &sx, &sy)) {
                        two = 1;
                        touch2(sx, sy, FB_W - 1 - sx, FB_H - 1 - sy,
                               TOUCH_DOWN);
                    } else {
                        menu_popup(&m_context, x, y);
                    }
                    break;
                }
                if (e.button.button != SDL_BUTTON_LEFT)
                    break;
                if (to_screen(x, y, &sx, &sy)) {
                    touching = 1;
                    touch(sx, sy, TOUCH_DOWN);
                } else {
                    const struct skin_key *k;

                    to_skin(x, y, &sx, &sy);
                    k = skin_key_at(&skin, sx, sy);
                    if (k && k->code >= 0 && k->code <= 50) {
                        mouse_key = k->code;
                        matrix_key(k->code, 1);
                    }
                }
                break;
            case SDL_MOUSEMOTION:
                x = e.motion.x;
                y = e.motion.y;
                to_output(&x, &y);
                if (!touching && !two) {
                    if (mouse_key < 0)
                        menu_mouse(e.type, x, y, &a);
                    break;
                }
                to_screen(x, y, &sx, &sy);
                sx = sx < 0 ? 0 : sx >= FB_W ? FB_W - 1 : sx;
                sy = sy < 0 ? 0 : sy >= FB_H ? FB_H - 1 : sy;
                if (two)
                    touch2(sx, sy, FB_W - 1 - sx, FB_H - 1 - sy, TOUCH_MOVE);
                else
                    touch(sx, sy, TOUCH_MOVE);
                break;
            case SDL_MOUSEWHEEL:
                if (touching || two || !e.wheel.y || menu_is_open())
                    break;
                SDL_GetMouseState(&x, &y);
                to_output(&x, &y);
                if (to_screen(x, y, &sx, &sy))
                    wheel_pinch(sx, sy,
                                (e.wheel.y > 0) == (e.wheel.direction
                                                    == SDL_MOUSEWHEEL_NORMAL)
                                ? 1 : -1);
                break;
            case SDL_MOUSEBUTTONUP:
                x = e.button.x;
                y = e.button.y;
                to_output(&x, &y);
                if (e.button.button == SDL_BUTTON_RIGHT && two) {
                    two = 0;
                    touch2(0, 0, 0, 0, TOUCH_UP);
                    break;
                }
                if (e.button.button == SDL_BUTTON_LEFT
                    && (touching || mouse_key >= 0)) {
                    if (touching) {
                        touching = 0;
                        touch(0, 0, TOUCH_UP);
                    }
                    if (mouse_key >= 0) {
                        matrix_key(mouse_key, 0);
                        /* ON after a power off: the calculator starts
                           again */
                        if (mouse_key == KEY_ON && off) {
                            qmp("{\"execute\":\"system_reset\"}\n", NULL, 0);
                            qmp("{\"execute\":\"cont\"}\n", NULL, 0);
                            off = 0;
                        }
                        mouse_key = -1;
                    }
                    break;
                }
                if (menu_mouse(e.type, x, y, &a) && a != ACT_NONE)
                    pending = a;
                break;
            }
        }
        ctl_poll();
        run_queue();
        run_pinch();
        watch_send();

        now = SDL_GetTicks();
        if (!welcome && now >= next_status) {
            const char *st = vm_status();

            if (!st) {
                gone = 1;
                goto out;
            }
            off = !strncmp(st, "shutdown", 8);
            next_status = now + 500;
        }
        if (!welcome && now >= next_screen) {
            long fb = off ? -1 : frame_offset();
            void *pixels;
            int pitch;

            if (SDL_LockTexture(lcd, NULL, &pixels, &pitch) == 0) {
                for (i = 0; i < FB_H; i++)
                    if (fb >= 0)
                        memcpy((uint8_t *)pixels + i * pitch,
                               ddr + fb + i * FB_W * 4, FB_W * 4);
                    else
                        memset((uint8_t *)pixels + i * pitch, 0, FB_W * 4);
                SDL_UnlockTexture(lcd);
            }
            next_screen = now + 25;
        }

        layout();
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        r = out_rect(0, 0, pw, ph);
        SDL_RenderCopy(ren, pic, NULL, &r);
        if (pressed)
            for (i = 0; i < skin.n_keys; i++) {
                const struct skin_key *k = &skin.keys[i];
                SDL_Rect src = { k->x, k->y, k->w, k->h };

                if (k->code >= 0 && k->code <= 50 && held[k->code]) {
                    r = out_rect(k->x, k->y, k->w, k->h);
                    SDL_RenderCopy(ren, pressed, &src, &r);
                }
            }
        r = out_rect(skin.screen_x, skin.screen_y, skin.screen_w,
                     skin.screen_h);
        SDL_RenderCopy(ren, lcd, NULL, &r);
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        menu_draw(ow, oh);
        if (shot && click_x >= 0 && SDL_GetTicks() + 1000 >= shot_at) {
            menu_mouse(SDL_MOUSEBUTTONDOWN, click_x, click_y, &a);
            menu_mouse(SDL_MOUSEBUTTONUP, click_x, click_y, &a);
            click_x = -1;
        }
        if (shot && SDL_GetTicks() >= shot_at) {
            /* tests: the window as drawn, then quit */
            SDL_Surface *img = SDL_CreateRGBSurfaceWithFormat(
                0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888);

            if (img && SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888,
                                            img->pixels, img->pitch) == 0)
                SDL_SaveBMP(img, shot);
            SDL_FreeSurface(img);
            /* --screen: the calculator's own 320 x 240, not drawn if dark */
            if (shot_screen && !welcome) {
                img = SDL_CreateRGBSurfaceWithFormat(0, FB_W, FB_H, 32,
                                                     SDL_PIXELFORMAT_RGB888);
                if (img && front_screen((uint32_t *)img->pixels) == 0)
                    SDL_SaveBMP(img, shot_screen);
                SDL_FreeSurface(img);
            }
            break;
        }
        SDL_RenderPresent(ren);
        capture_draw();
        if (pending != ACT_NONE) {
            a = pending;
            pending = ACT_NONE;
            status = do_action(a);
            if (status)
                break;
        }
    }
out:
    capture_close();
    /* Leaving: the calculator powers off first and saves its state; not for
       Reset (its NAND is put back), nor for the tests' shots. The window
       goes away at once. */
    if (!welcome && !gone && !shot && status != EXIT_RESET && !off) {
        SDL_HideWindow(win);
        SDL_PumpEvents();
        power_off();
    }
    if (font)
        TTF_CloseFont(font);
    TTF_Quit();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    IMG_Quit();
    SDL_Quit();
    return status == EXIT_RESET || status == EXIT_UPDATE ? status : 0;
}
