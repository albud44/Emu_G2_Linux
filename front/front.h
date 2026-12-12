/*
 * front.h - what the window's modules share: the calculator screen, the
 * window's texts, typeface and settings (conf.c).
 */
#ifndef FRONT_H
#define FRONT_H

#include <stdint.h>
#include <stdio.h>

#define logmsg(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))

/* The G2's screen, 320 x 240 XRGB8888; -1 while it is dark. */
int front_screen(uint32_t *out);

/* The menus' languages. */
#define LANG_EN 1
#define LANG_FR 3

/* Our texts beside the menus' (conf.c). */
#define T_INSTALL 0x10001
#define T_FIRMWARE 0x10002
#define T_FILTER 0x10003
#define T_VIEW1 0x10004
#define T_VIEW2 0x10005
#define T_WELCOME 0x10006
#define T_NEW 0x10007
#define T_UPDATE 0x10008
#define T_ABOUT 0x10009
#define T_NOT_FOUND 0x1000a
#define T_SEND_FAILED 0x1000b
#define T_HELP_EMU 0x1000c
#define T_ABOUT_MENU 0x1000d
#define T_NO_USB 0x1000e
#define T_SKIN_PORTRAIT 0x1000f
#define T_SKIN_LANDSCAPE 0x10010

/* A text by its id, in the menus' language (malloc'd). */
char *front_label(int id);
void labels_language(int language);

/* The menus' typeface: a free font of the system ("" if none). */
const char *front_font_path(void);

/* The window's settings, "Key=value" lines saved at each change. */
void conf_load(const char *path);
int conf_get_int(const char *key, int def);
void conf_set_int(const char *key, int v);
const char *conf_get_str(const char *key, const char *def);
void conf_set_str(const char *key, const char *v);

#endif
