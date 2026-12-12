/*
 * desktop.h - what the desktop provides around the SDL windows: running a
 * helper program, the pictures folder, the file choosers (kdialog or
 * zenity). Used by prime-emu's capture window and by ck-linux.
 */
#ifndef DESKTOP_H
#define DESKTOP_H

#include <SDL.h>
#include <stddef.h>

/* 1 if prog is an executable in $PATH. */
int desktop_in_path(const char *prog);

/* Run argv and wait for it: stdin from in_fd (or none), stdout into out
   (or none). Its exit status, or -1. */
int desktop_run(char *const argv[], int in_fd, char *out, size_t n);

/* An XDG user folder by its key in ~/.config/user-dirs.dirs ("PICTURES",
   "DOCUMENTS"...), else the home folder. */
void desktop_user_dir(const char *which, char *out, size_t n);

/* XDG pictures folder, else the home folder. */
void desktop_pictures_dir(char *out, size_t n);

/* The desktop's "save as" file chooser, with Qt-style filters
   ("Name (*.png);;Name (*.bmp)") and a proposed path: 1 with the chosen
   path, 0 if cancelled, -1 without kdialog nor zenity. */
int desktop_choose_file(const char *title, const char *qt_filter,
                        const char *start, char *path, size_t n);

/* The desktop's "open" file chooser, several files at once, starting in
   the folder start: 1 with the chosen paths, one per line, 0 if
   cancelled, -1 without kdialog nor zenity. */
int desktop_open_files(const char *title, const char *qt_filter,
                       const char *start, char *paths, size_t n);

/* The desktop's folder chooser, starting in start: 1 with the chosen
   folder, 0 if cancelled, -1 without kdialog nor zenity. */
int desktop_choose_folder(const char *title, const char *start, char *path,
                          size_t n);

/* Ask for a line of text (label, then a field holding initial): 1 with the
   text in out, 0 if cancelled, -1 without kdialog nor zenity. */
int desktop_ask_text(const char *title, const char *label,
                     const char *initial, char *out, size_t n);

/* Copy picture s to the clipboard as PNG, handed to wl-copy or xclip,
   which keep it in the background: NULL, or what went wrong. */
const char *desktop_copy_png(SDL_Surface *s);

#endif
