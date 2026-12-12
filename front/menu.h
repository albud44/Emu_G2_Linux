/*
 * menu.h - a menu bar and pop-up menus drawn in the SDL window, in place of
 * the QMenuBar and the context menu of HPPrime.exe's main window (built by
 * 0x2e630, see docs/CARTOGRAPHIE.md).
 *
 * Coordinates are renderer output pixels. Menus are owned by the caller;
 * this module keeps the text textures and what is open.
 */
#ifndef MENU_H
#define MENU_H

#include <SDL.h>
#include <SDL_ttf.h>

#define MENU_MAX_ITEMS 16

struct menu;

struct menu_item {
    char *label;         /* UTF-8; NULL for a separator */
    char *shortcut;      /* shown on the right, or NULL */
    int action;          /* returned by menu_mouse() when chosen */
    int enabled;
    int checked;         /* -1: not checkable, else 0 or 1 */
    struct menu *sub;    /* opens on hover instead of an action */
    SDL_Texture *icon;   /* drawn in the check column, or NULL (not owned) */
    SDL_Texture *tex, *sc_tex;
    int w, h, sc_w, gen;
};

struct menu {
    struct menu_item items[MENU_MAX_ITEMS];
    int n;
};

/* Empty a menu (its submenus are left alone). */
void menu_clear(struct menu *m);

/* Append an item; label NULL appends a separator. */
void menu_add(struct menu *m, const char *label, const char *shortcut,
              int action, int enabled, int checked, struct menu *sub);

/* Give the last item added an icon (the caller keeps it alive). */
void menu_set_icon(struct menu *m, SDL_Texture *icon);

/* Renderer and font to draw with; a new font redraws every text. */
void menu_setup(SDL_Renderer *r, TTF_Font *font);

/* The bar (its items open their submenus), shown or not. */
void menu_set_bar(struct menu *bar, int visible);
int menu_bar_height(void);

/* Where the next events and drawing happen: an area w x h (0, 0: the
   renderer's output) that pop-ups are kept in, with the bar or not, and
   the open pop-ups drawn there or not (they belong to another window drawn
   through a texture of the same renderer). */
void menu_set_area(int w, int h, int with_bar, int with_popups);

/* Open m as a pop-up menu at (x, y). */
void menu_popup(struct menu *m, int x, int y);
int menu_is_open(void);
void menu_close(void);

/* A mouse event (SDL_MOUSEBUTTONDOWN/UP/MOTION) at (x, y): 1 if the menus
   took it. *action is set when an item is chosen, else -1. */
int menu_mouse(Uint32 type, int x, int y, int *action);

/* Draw the bar across width w (unless the area has none), then the open
   menus. */
void menu_draw(int w, int h);

#endif
