/*
 * menu.c - menu bar and pop-up menus drawn with SDL and SDL_ttf.
 *
 * Behaves like a QMenuBar: a click on a bar title opens its menu, moving
 * across the bar switches menus, hovering an item with a submenu opens it
 * on the right, releasing the button on an item chooses it, a click
 * outside closes everything.
 */
#include <stdlib.h>
#include <string.h>

#include "menu.h"

#define LEVELS 4

static SDL_Renderer *ren;
static TTF_Font *font;
static int gen = 1;             /* bumped when the font changes */

static struct menu *bar;
static int bar_visible, bar_open = -1, bar_hover = -1;
/* where the pop-ups are, from menu_set_area */
static int area_w, area_h, area_bar = 1, area_popups = 1;

static struct {
    struct menu *m;
    int x, y, w, h, hover;
} open[LEVELS];
static int n_open;

/* ---- building ------------------------------------------------------------ */

static void drop_textures(struct menu_item *it)
{
    if (it->tex)
        SDL_DestroyTexture(it->tex);
    if (it->sc_tex)
        SDL_DestroyTexture(it->sc_tex);
    it->tex = it->sc_tex = NULL;
    it->gen = 0;
}

void menu_clear(struct menu *m)
{
    int i;

    for (i = 0; i < m->n; i++) {
        drop_textures(&m->items[i]);
        free(m->items[i].label);
        free(m->items[i].shortcut);
    }
    memset(m, 0, sizeof(*m));
    menu_close();
}

void menu_add(struct menu *m, const char *label, const char *shortcut,
              int action, int enabled, int checked, struct menu *sub)
{
    struct menu_item *it;

    if (m->n == MENU_MAX_ITEMS)
        return;
    it = &m->items[m->n++];
    memset(it, 0, sizeof(*it));
    it->label = label ? strdup(label) : NULL;
    it->shortcut = shortcut ? strdup(shortcut) : NULL;
    it->action = action;
    it->enabled = enabled;
    it->checked = checked;
    it->sub = sub;
}

void menu_set_icon(struct menu *m, SDL_Texture *icon)
{
    if (m->n)
        m->items[m->n - 1].icon = icon;
}

void menu_setup(SDL_Renderer *r, TTF_Font *f)
{
    ren = r;
    font = f;
    gen++;
}

void menu_set_area(int w, int h, int with_bar, int with_popups)
{
    area_w = w;
    area_h = h;
    area_bar = with_bar;
    area_popups = with_popups;
}

/* The size pop-ups are kept in. */
static void area_size(int *w, int *h)
{
    *w = area_w;
    *h = area_h;
    if (!area_w || !area_h)
        SDL_GetRendererOutputSize(ren, w, h);
}

void menu_set_bar(struct menu *b, int visible)
{
    bar = b;
    bar_visible = visible;
    menu_close();
}

/* ---- metrics ------------------------------------------------------------- */

static int font_h(void) { return font ? TTF_FontHeight(font) : 16; }
static int pad(void) { return font_h() / 3 > 3 ? font_h() / 3 : 3; }
static int item_h(const struct menu_item *it)
{
    return it->label ? font_h() + pad() : pad() + 1;
}

int menu_bar_height(void)
{
    return bar && bar_visible ? font_h() + pad() : 0;
}

static SDL_Texture *text(const char *s, int enabled, int *w)
{
    SDL_Color c = enabled ? (SDL_Color){ 0, 0, 0, 255 }
                          : (SDL_Color){ 0x6d, 0x6d, 0x6d, 255 };
    SDL_Surface *sf;
    SDL_Texture *t;

    *w = 0;
    if (!font || !s[0] || !(sf = TTF_RenderUTF8_Blended(font, s, c)))
        return NULL;
    t = SDL_CreateTextureFromSurface(ren, sf);
    *w = sf->w;
    SDL_FreeSurface(sf);
    return t;
}

static void ensure(struct menu_item *it)
{
    if (it->gen == gen || !it->label)
        return;
    drop_textures(it);
    it->tex = text(it->label, it->enabled, &it->w);
    it->h = font_h();
    if (it->shortcut)
        it->sc_tex = text(it->shortcut, it->enabled, &it->sc_w);
    it->gen = gen;
}

/* Width and height of a drop-down menu. */
/* The column of checks and icons: wider when the menu has icons, as Qt
   leaves room between an icon and its text. */
static int col_w(const struct menu *m)
{
    int i;

    for (i = 0; i < m->n; i++)
        if (m->items[i].icon)
            return font_h() + 2 * pad();
    return font_h();
}

static void menu_size(struct menu *m, int *w, int *h)
{
    int i, lw = 0, sw = 0;

    *h = 2;
    for (i = 0; i < m->n; i++) {
        struct menu_item *it = &m->items[i];

        ensure(it);
        *h += item_h(it);
        if (it->w > lw)
            lw = it->w;
        if (it->sc_w > sw)
            sw = it->sc_w;
    }
    /* check column, label, gap, shortcut, submenu arrow column */
    *w = 2 + col_w(m) + lw + (sw ? 2 * font_h() + sw : 0) + font_h() + pad();
}

static int bar_item_x(int index, int *w)
{
    int i, x = pad() / 2;

    for (i = 0; i < bar->n; i++) {
        ensure(&bar->items[i]);
        *w = bar->items[i].w + 2 * pad();
        if (i == index)
            return x;
        x += *w;
    }
    return -1;
}

static int bar_item_at(int x, int y)
{
    int i, w;

    if (!area_bar || !menu_bar_height() || y < 0 || y >= menu_bar_height())
        return -1;
    for (i = 0; i < bar->n; i++) {
        int bx = bar_item_x(i, &w);

        if (x >= bx && x < bx + w)
            return i;
    }
    return -1;
}

/* ---- opening ------------------------------------------------------------- */

static void open_at(int level, struct menu *m, int x, int y)
{
    int ow = 0, oh = 0, w, h;

    if (level >= LEVELS)
        return;
    menu_size(m, &w, &h);
    area_size(&ow, &oh);
    if (x + w > ow)
        x = ow - w > 0 ? ow - w : 0;
    if (y + h > oh)
        y = oh - h > 0 ? oh - h : 0;
    open[level].m = m;
    open[level].x = x;
    open[level].y = y;
    open[level].w = w;
    open[level].h = h;
    open[level].hover = -1;
    n_open = level + 1;
}

static void open_bar_item(int b)
{
    int w, x = bar_item_x(b, &w);

    n_open = 0;
    bar_open = -1;
    if (!bar->items[b].sub)
        return;
    bar_open = b;
    open_at(0, bar->items[b].sub, x, menu_bar_height());
}

void menu_popup(struct menu *m, int x, int y)
{
    bar_open = -1;
    open_at(0, m, x, y);
}

int menu_is_open(void)
{
    return n_open > 0;
}

void menu_close(void)
{
    n_open = 0;
    bar_open = -1;
}

/* Deepest open menu under (x, y), and the item there (-1: none). */
static int level_at(int x, int y, int *item, int *item_y)
{
    int l, i, iy;

    for (l = n_open - 1; l >= 0; l--) {
        if (x < open[l].x || x >= open[l].x + open[l].w || y < open[l].y
            || y >= open[l].y + open[l].h)
            continue;
        *item = -1;
        iy = open[l].y + 1;
        for (i = 0; i < open[l].m->n; i++) {
            int ih = item_h(&open[l].m->items[i]);

            if (y >= iy && y < iy + ih && open[l].m->items[i].label) {
                *item = i;
                *item_y = iy;
            }
            iy += ih;
        }
        return l;
    }
    return -1;
}

/* ---- events -------------------------------------------------------------- */

int menu_mouse(Uint32 type, int x, int y, int *action)
{
    int b = bar_item_at(x, y), l, i = -1, iy = 0;

    *action = -1;
    if (type == SDL_MOUSEMOTION) {
        bar_hover = b;
        if (!n_open)
            return 0;
        if (b >= 0 && bar_open >= 0 && b != bar_open) {
            open_bar_item(b);
            return 1;
        }
        l = level_at(x, y, &i, &iy);
        if (l < 0)
            return 1;
        open[l].hover = i;
        if (i >= 0 && open[l].m->items[i].sub && open[l].m->items[i].enabled) {
            struct menu *sub = open[l].m->items[i].sub;
            int sw, sh, ow, oh, sx = open[l].x + open[l].w - 2;

            if (n_open <= l + 1 || open[l + 1].m != sub) {
                /* on the right, or on the left when it does not fit */
                menu_size(sub, &sw, &sh);
                area_size(&ow, &oh);
                if (sx + sw > ow && open[l].x - sw + 2 >= 0)
                    sx = open[l].x - sw + 2;
                open_at(l + 1, sub, sx, iy - 1);
            }
        } else {
            n_open = l + 1;
        }
        return 1;
    }
    if (type == SDL_MOUSEBUTTONDOWN) {
        if (b >= 0) {
            if (b == bar_open)
                menu_close();
            else
                open_bar_item(b);
            return 1;
        }
        if (n_open) {
            if (level_at(x, y, &i, &iy) < 0)
                menu_close();
            return 1;
        }
        return area_bar && y < menu_bar_height();
    }
    if (type == SDL_MOUSEBUTTONUP) {
        if (n_open) {
            l = level_at(x, y, &i, &iy);
            if (l >= 0 && i >= 0) {
                struct menu_item *it = &open[l].m->items[i];

                if (it->enabled && !it->sub) {
                    *action = it->action;
                    menu_close();
                }
            }
            return 1;
        }
        return area_bar && y < menu_bar_height();
    }
    return 0;
}

/* ---- drawing ------------------------------------------------------------- */

static void fill(int x, int y, int w, int h, Uint32 rgb)
{
    SDL_Rect r = { x, y, w, h };

    SDL_SetRenderDrawColor(ren, rgb >> 16, rgb >> 8 & 0xff, rgb & 0xff, 255);
    SDL_RenderFillRect(ren, &r);
}

static void frame(int x, int y, int w, int h, Uint32 rgb)
{
    SDL_Rect r = { x, y, w, h };

    SDL_SetRenderDrawColor(ren, rgb >> 16, rgb >> 8 & 0xff, rgb & 0xff, 255);
    SDL_RenderDrawRect(ren, &r);
}

static void blit(SDL_Texture *t, int x, int y)
{
    SDL_Rect r = { x, y, 0, 0 };

    if (!t)
        return;
    SDL_QueryTexture(t, NULL, NULL, &r.w, &r.h);
    SDL_RenderCopy(ren, t, NULL, &r);
}

/* A tick in the square (x, y, s). */
static void draw_check(int x, int y, int s)
{
    int t;

    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    for (t = 0; t < 2; t++) {
        SDL_RenderDrawLine(ren, x + s / 5, y + s / 2 + t, x + s * 2 / 5,
                           y + s * 7 / 10 + t);
        SDL_RenderDrawLine(ren, x + s * 2 / 5, y + s * 7 / 10 + t,
                           x + s * 4 / 5, y + s * 3 / 10 + t);
    }
}

/* A right-pointing triangle in the square (x, y, s). */
static void draw_arrow(int x, int y, int s)
{
    int i, n = s / 4;

    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    for (i = 0; i <= n; i++)
        SDL_RenderDrawLine(ren, x + s / 3 + i, y + s / 2 - (n - i),
                           x + s / 3 + i, y + s / 2 + (n - i));
}

static void draw_menu(int l)
{
    struct menu *m = open[l].m;
    int i, x = open[l].x, iy = open[l].y + 1, fh = font_h(), cw = col_w(m);

    fill(x, open[l].y, open[l].w, open[l].h, 0xf2f2f2);
    frame(x, open[l].y, open[l].w, open[l].h, 0xa0a0a0);
    for (i = 0; i < m->n; i++) {
        struct menu_item *it = &m->items[i];
        int ih = item_h(it);

        if (!it->label) {
            fill(x + cw, iy + ih / 2, open[l].w - cw - pad(), 1, 0xd7d7d7);
            iy += ih;
            continue;
        }
        ensure(it);
        if (i == open[l].hover && it->enabled)
            fill(x + 2, iy, open[l].w - 4, ih, 0x91c9f7);
        if (it->checked > 0 && it->icon) {
            /* a checked item with an icon: the icon in a blue square */
            fill(x + 2, iy + 1, cw - 2, ih - 2, 0x91c9f7);
            frame(x + 2, iy + 1, cw - 2, ih - 2, 0x3399ff);
        } else if (it->checked > 0) {
            draw_check(x + 1, iy + (ih - fh) / 2, fh);
        }
        if (it->icon) {
            SDL_Rect r = { x + 2 + (cw - fh) / 2, iy + (ih - fh) / 2 + 1,
                           fh - 2, fh - 2 };

            SDL_SetTextureAlphaMod(it->icon, it->enabled ? 255 : 110);
            SDL_RenderCopy(ren, it->icon, NULL, &r);
            SDL_SetTextureAlphaMod(it->icon, 255);
        }
        blit(it->tex, x + 1 + cw, iy + (ih - it->h) / 2);
        if (it->sc_tex)
            blit(it->sc_tex, x + open[l].w - 1 - fh - it->sc_w,
                 iy + (ih - it->h) / 2);
        if (it->sub)
            draw_arrow(x + open[l].w - 1 - fh, iy + (ih - fh) / 2, fh);
        iy += ih;
    }
}

void menu_draw(int w, int h)
{
    int i, l, bh = area_bar ? menu_bar_height() : 0;

    (void)h;
    if (bh) {
        fill(0, 0, w, bh, 0xf0f0f0);
        for (i = 0; i < bar->n; i++) {
            int iw, x = bar_item_x(i, &iw);

            if (i == bar_open || (!n_open && i == bar_hover)) {
                fill(x, 0, iw, bh, i == bar_open ? 0xcce8ff : 0xe5f3ff);
                frame(x, 0, iw, bh, 0x99d1ff);
            }
            blit(bar->items[i].tex, x + pad(), (bh - bar->items[i].h) / 2);
        }
    }
    for (l = 0; area_popups && l < n_open; l++)
        draw_menu(l);
}
