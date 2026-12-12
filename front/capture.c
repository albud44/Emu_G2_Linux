/*
 * capture.c - the Screen capture window (HP's ScreenCaptureWindow, built
 * by 0x1e9a0, 0x1f5b0 and 0x1f210).
 *
 * As in HP's window:
 * - the screen is frozen when the window opens, Refresh (F5) takes it
 *   again;
 * - Border (0..4, setting ScreenshotBorder) frames it in black with a
 *   white line, Size (1..3, ScreenshotScale) enlarges the saved or copied
 *   picture without smoothing (0x1fd10, 0x200e0); the preview is at size 1;
 * - Copy to clipboard (Ctrl+C) and Save as (Ctrl+Shift+S, PNG, BMP or JPEG
 *   by the file's extension).
 * SDL 2 only copies text: the PNG goes to wl-copy or xclip. The file
 * chooser is the desktop's, through kdialog or zenity.
 *
 * Copied from prime-emu (Driver_usb_hp_prime/prime_emulator_linux/src);
 * here the settings are prive/front.conf's, the texts and typeface conf.c's.
 */
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include "capture.h"
#include "desktop.h"
#include "front.h"

#define FB_W 320
#define FB_H 240
#define MARGIN 11
#define GAP 6

enum { B_REFRESH, B_COPY, B_SAVE, N_BUTTONS };
enum { S_BORDER, S_SIZE, N_SLIDERS };

static SDL_Window *win;
static SDL_Renderer *ren;
static TTF_Font *font;
static int font_size;
static uint32_t shot[FB_W * FB_H];  /* the screen when captured */
static SDL_Texture *preview;
static int dirty;

static struct {
    int id;                 /* text in the core's table */
    const char *suffix;
    char *text;
    SDL_Rect r;
} buttons[N_BUTTONS] = {
    { 0x23c, NULL, NULL, { 0 } },
    { 0x307, NULL, NULL, { 0 } },
    { 0x264, "\xe2\x80\xa6", NULL, { 0 } },  /* "Save as…" */
};

static struct {
    int id;
    const char *key;        /* in front.conf */
    int min, max, value;
    char *text;
    SDL_Rect r;             /* the groove and its ticks */
} sliders[N_SLIDERS] = {
    { 0x26b, "ScreenshotBorder", 0, 4, 0, NULL, { 0 } },
    { 0x26c, "ScreenshotScale", 1, 3, 1, NULL, { 0 } },
};

static int hover = -1, pushed = -1, dragging = -1;
static int box_w, box_h;    /* the preview area */
static int win_w, win_h;

/* ---- the picture --------------------------------------------------------- */

/* The screen in its frame, enlarged `scale` times (0x200e0): `border`
   black pixels, then a white line when there is a border. */
static SDL_Surface *picture(int scale)
{
    int b = sliders[S_BORDER].value, e = b ? b + 1 : 0;
    int w = (FB_W + 2 * e) * scale, h = (FB_H + 2 * e) * scale, x, y;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32,
                                                    SDL_PIXELFORMAT_ARGB8888);

    if (!s)
        return NULL;
    for (y = 0; y < h; y++) {
        uint32_t *row = (uint32_t *)((uint8_t *)s->pixels + y * s->pitch);
        int sy = y / scale - e;

        for (x = 0; x < w; x++) {
            int sx = x / scale - e;

            if (sx >= 0 && sx < FB_W && sy >= 0 && sy < FB_H)
                row[x] = shot[sy * FB_W + sx] | 0xff000000;
            else if (sx >= -1 && sx <= FB_W && sy >= -1 && sy <= FB_H)
                row[x] = 0xffffffff;
            else
                row[x] = 0xff000000;
        }
    }
    return s;
}

static void update_preview(void)
{
    SDL_Surface *s = picture(1);

    if (preview)
        SDL_DestroyTexture(preview);
    preview = s ? SDL_CreateTextureFromSurface(ren, s) : NULL;
    SDL_FreeSurface(s);
    dirty = 1;
}

/* ---- helpers ------------------------------------------------------------- */

static void message(const char *text)
{
    char *title = front_label(0x269);

    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title, text, win);
    free(title);
}

/* ---- actions ------------------------------------------------------------- */

static void refresh(void)
{
    if (front_screen(shot) == 0)
        update_preview();
}

/* Copy to clipboard: the picture as PNG (common/src/desktop.c). */
static void copy(void)
{
    SDL_Surface *s = picture(sliders[S_SIZE].value);
    const char *err = desktop_copy_png(s);

    SDL_FreeSurface(s);
    if (err)
        message(err);
}

/* Save as (0x20340): title 0x25f, filters 0x260; the format follows the
   extension, PNG when there is none. */
static void save(void)
{
    char dir[PATH_MAX], start[PATH_MAX + 64], path[PATH_MAX + 64], stamp[32];
    char *title = front_label(0x25f), *filter = front_label(0x260);
    const char *ext;
    time_t now = time(NULL);
    SDL_Surface *s;
    int r, ok;

    desktop_pictures_dir(dir, sizeof(dir));
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", localtime(&now));
    snprintf(start, sizeof(start), "%s/HP Prime %s.png", dir, stamp);
    r = desktop_choose_file(title, filter, start, path, sizeof(path));
    free(title);
    free(filter);
    dirty = 1;
    if (r == 0)
        return;
    if (r < 0)  /* no file chooser: straight into the pictures folder */
        snprintf(path, sizeof(path), "%s", start);
    ext = strrchr(path, '.');
    if (!ext || strchr(ext, '/')) {
        strncat(path, ".png", sizeof(path) - strlen(path) - 1);
        ext = strrchr(path, '.');
    }
    s = picture(sliders[S_SIZE].value);
    if (!s)
        ok = -1;
    else if (!strcasecmp(ext, ".bmp"))
        ok = SDL_SaveBMP(s, path);
    else if (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg"))
        ok = IMG_SaveJPG(s, path, 90);
    else
        ok = IMG_SavePNG(s, path);
    SDL_FreeSurface(s);
    if (ok < 0)
        message(SDL_GetError());
    else if (r < 0)
        message(path);
}

static void act(int b)
{
    switch (b) {
    case B_REFRESH: refresh(); break;
    case B_COPY: copy(); break;
    case B_SAVE: save(); break;
    }
}

/* ---- layout and drawing -------------------------------------------------- */

static int text_w(const char *s)
{
    int w = 0, h;

    if (font && s && s[0])
        TTF_SizeUTF8(font, s, &w, &h);
    return w;
}

static int font_h(void) { return font ? TTF_FontHeight(font) : 16; }

/* Place the preview, a row per slider, then the buttons; sets the window
   size. */
static void layout(void)
{
    int fh = font_h(), bh = fh + 10, lw = 0, vw = text_w("\xc3\x97" "3");
    int cw, bw[N_BUTTONS], sum = 0, i, y, x;

    box_w = FB_W + 2 * (sliders[S_BORDER].max + 1);
    box_h = FB_H + 2 * (sliders[S_BORDER].max + 1);
    for (i = 0; i < N_SLIDERS; i++)
        if (text_w(sliders[i].text) > lw)
            lw = text_w(sliders[i].text);
    for (i = 0; i < N_BUTTONS; i++) {
        bw[i] = text_w(buttons[i].text) + 2 * fh;
        sum += bw[i] + 2 * GAP;
    }
    cw = sum > box_w ? sum : box_w;
    y = MARGIN + box_h + 2 * GAP;
    for (i = 0; i < N_SLIDERS; i++) {
        sliders[i].r = (SDL_Rect){ MARGIN + lw + 2 * GAP, y,
                                   cw - lw - vw - 4 * GAP, fh + 8 };
        y += fh + 8 + GAP;
    }
    y += GAP;
    buttons[B_REFRESH].r = (SDL_Rect){ MARGIN, y, bw[B_REFRESH], bh };
    x = MARGIN + cw - bw[B_SAVE];
    buttons[B_SAVE].r = (SDL_Rect){ x, y, bw[B_SAVE], bh };
    x -= GAP + bw[B_COPY];
    buttons[B_COPY].r = (SDL_Rect){ x, y, bw[B_COPY], bh };
    win_w = cw + 2 * MARGIN;
    win_h = y + bh + MARGIN;
}

static void fill(SDL_Rect r, Uint32 rgb)
{
    SDL_SetRenderDrawColor(ren, rgb >> 16, rgb >> 8 & 0xff, rgb & 0xff, 255);
    SDL_RenderFillRect(ren, &r);
}

static void frame(SDL_Rect r, Uint32 rgb)
{
    SDL_SetRenderDrawColor(ren, rgb >> 16, rgb >> 8 & 0xff, rgb & 0xff, 255);
    SDL_RenderDrawRect(ren, &r);
}

/* Text at (x, y), or centred in r when r is given. */
static void draw_text(const char *s, int x, int y, const SDL_Rect *r)
{
    SDL_Surface *sf;
    SDL_Texture *t;
    SDL_Rect d;

    if (!font || !s || !s[0]
        || !(sf = TTF_RenderUTF8_Blended(font, s, (SDL_Color){ 0, 0, 0, 255 })))
        return;
    t = SDL_CreateTextureFromSurface(ren, sf);
    d = (SDL_Rect){ x, y, sf->w, sf->h };
    if (r) {
        d.x = r->x + (r->w - sf->w) / 2;
        d.y = r->y + (r->h - sf->h) / 2;
    }
    SDL_RenderCopy(ren, t, NULL, &d);
    SDL_DestroyTexture(t);
    SDL_FreeSurface(sf);
}

/* Where value v sits on slider i. */
static int slider_x(int i, int v)
{
    const SDL_Rect *r = &sliders[i].r;

    return r->x + 5 + (r->w - 10) * (v - sliders[i].min)
                          / (sliders[i].max - sliders[i].min);
}

static void draw_slider(int i)
{
    const SDL_Rect *r = &sliders[i].r;
    int v, mid = r->y + r->h / 2 - 2, x = slider_x(i, sliders[i].value);
    char value[16];

    draw_text(sliders[i].text, MARGIN, r->y + (r->h - font_h()) / 2, NULL);
    fill((SDL_Rect){ r->x + 5, mid, r->w - 10, 4 }, 0xc0c0c0);
    for (v = sliders[i].min; v <= sliders[i].max; v++)
        fill((SDL_Rect){ slider_x(i, v), r->y + r->h - 4, 1, 4 }, 0x707070);
    fill((SDL_Rect){ x - 4, r->y + 2, 9, r->h - 8 },
         dragging == i ? 0x005499 : 0x0078d7);
    if (i == S_SIZE)
        snprintf(value, sizeof(value), "\xc3\x97%d", sliders[i].value);
    else
        snprintf(value, sizeof(value), "%d", sliders[i].value);
    draw_text(value, r->x + r->w + 2 * GAP, r->y + (r->h - font_h()) / 2,
              NULL);
}

static void draw_button(int i)
{
    SDL_Rect r = buttons[i].r;
    int down = pushed == i && hover == i;

    fill(r, down ? 0xcce4f7 : hover == i ? 0xe5f1fb : 0xe1e1e1);
    frame(r, down ? 0x005499 : hover == i ? 0x0078d7 : 0xadadad);
    draw_text(buttons[i].text, 0, 0, &r);
}

void capture_draw(void)
{
    int i, w, h;

    if (!win || !dirty)
        return;
    dirty = 0;
    SDL_SetRenderDrawColor(ren, 0xf0, 0xf0, 0xf0, 255);
    SDL_RenderClear(ren);
    if (preview) {
        SDL_QueryTexture(preview, NULL, NULL, &w, &h);
        SDL_RenderCopy(ren, preview, NULL,
                       &(SDL_Rect){ (win_w - w) / 2, MARGIN + (box_h - h) / 2,
                                    w, h });
    }
    for (i = 0; i < N_SLIDERS; i++)
        draw_slider(i);
    for (i = 0; i < N_BUTTONS; i++)
        draw_button(i);
    SDL_RenderPresent(ren);
}

/* ---- events -------------------------------------------------------------- */

static int inside(const SDL_Rect *r, int x, int y)
{
    return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static int button_at(int x, int y)
{
    int i;

    for (i = 0; i < N_BUTTONS; i++)
        if (inside(&buttons[i].r, x, y))
            return i;
    return -1;
}

/* Slider i to the tick nearest to x, kept in the settings. */
static void slide(int i, int x)
{
    const SDL_Rect *r = &sliders[i].r;
    int span = sliders[i].max - sliders[i].min, w = r->w - 10;
    int v = sliders[i].min + ((x - r->x - 5) * span + w / 2) / w;

    v = v < sliders[i].min ? sliders[i].min
        : v > sliders[i].max ? sliders[i].max : v;
    if (v == sliders[i].value)
        return;
    sliders[i].value = v;
    conf_set_int(sliders[i].key, v);
    if (i == S_BORDER)
        update_preview();
    dirty = 1;
}

static void on_key(const SDL_KeyboardEvent *k)
{
    SDL_Keymod m = k->keysym.mod;

    if (k->type != SDL_KEYDOWN || k->repeat)
        return;
    if (k->keysym.sym == SDLK_F5)
        act(B_REFRESH);
    else if (k->keysym.sym == SDLK_c && (m & KMOD_CTRL))
        act(B_COPY);
    else if (k->keysym.sym == SDLK_s && (m & KMOD_CTRL) && (m & KMOD_SHIFT))
        act(B_SAVE);
    else if (k->keysym.sym == SDLK_ESCAPE)
        capture_close();
}

int capture_event(const SDL_Event *e)
{
    Uint32 id;
    int i, b;

    if (!win)
        return 0;
    switch (e->type) {
    case SDL_WINDOWEVENT: id = e->window.windowID; break;
    case SDL_KEYDOWN:
    case SDL_KEYUP: id = e->key.windowID; break;
    case SDL_TEXTINPUT: id = e->text.windowID; break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP: id = e->button.windowID; break;
    case SDL_MOUSEMOTION: id = e->motion.windowID; break;
    case SDL_MOUSEWHEEL: id = e->wheel.windowID; break;
    default: return 0;
    }
    if (id != SDL_GetWindowID(win))
        return 0;
    switch (e->type) {
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_CLOSE)
            capture_close();
        else if (e->window.event == SDL_WINDOWEVENT_LEAVE && hover >= 0)
            hover = -1;
        dirty = 1;
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        on_key(&e->key);
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (e->button.button != SDL_BUTTON_LEFT)
            break;
        pushed = button_at(e->button.x, e->button.y);
        for (i = 0; i < N_SLIDERS; i++)
            if (inside(&sliders[i].r, e->button.x, e->button.y)) {
                dragging = i;
                slide(i, e->button.x);
            }
        dirty = 1;
        break;
    case SDL_MOUSEMOTION:
        if (dragging >= 0)
            slide(dragging, e->motion.x);
        b = button_at(e->motion.x, e->motion.y);
        if (b != hover) {
            hover = b;
            dirty = 1;
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (e->button.button != SDL_BUTTON_LEFT)
            break;
        b = pushed;
        pushed = -1;
        dragging = -1;
        dirty = 1;
        if (b >= 0 && b == button_at(e->button.x, e->button.y))
            act(b);
        break;
    }
    return 1;
}

/* ---- opening and closing ------------------------------------------------- */

void capture_open(int font_px)
{
    char *title;
    int i;

    if (win) {
        refresh();
        SDL_RaiseWindow(win);
        return;
    }
    if (front_screen(shot) < 0)
        return;
    if (!font || font_size != font_px) {
        if (font)
            TTF_CloseFont(font);
        font = TTF_OpenFont(front_font_path(), font_px);
        font_size = font_px;
    }
    for (i = 0; i < N_BUTTONS; i++) {
        char *t = front_label(buttons[i].id);

        if (buttons[i].suffix && asprintf(&buttons[i].text, "%s%s", t,
                                          buttons[i].suffix) >= 0)
            free(t);
        else
            buttons[i].text = t;
    }
    for (i = 0; i < N_SLIDERS; i++) {
        int v = conf_get_int(sliders[i].key, sliders[i].value);

        sliders[i].text = front_label(sliders[i].id);
        sliders[i].value = v < sliders[i].min ? sliders[i].min
                           : v > sliders[i].max ? sliders[i].max : v;
    }
    layout();
    title = front_label(0x269);
    win = SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED,
                           SDL_WINDOWPOS_UNDEFINED, win_w, win_h, 0);
    free(title);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE) : NULL;
    if (!ren) {
        logmsg("capture window: %s", SDL_GetError());
        capture_close();
        return;
    }
    update_preview();
    hover = pushed = dragging = -1;
}

void capture_close(void)
{
    int i;

    for (i = 0; i < N_BUTTONS; i++) {
        free(buttons[i].text);
        buttons[i].text = NULL;
    }
    for (i = 0; i < N_SLIDERS; i++) {
        free(sliders[i].text);
        sliders[i].text = NULL;
    }
    if (preview)
        SDL_DestroyTexture(preview);
    if (ren)
        SDL_DestroyRenderer(ren);
    if (win)
        SDL_DestroyWindow(win);
    preview = NULL;
    ren = NULL;
    win = NULL;
}
