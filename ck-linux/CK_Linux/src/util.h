/*
 * util.h - files and UTF-16 text, for the mirror and the messages.
 */
#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdint.h>

/* The contents of path, malloc'ed (at least 1 byte), *len bytes; NULL if
   it cannot be read. */
/* 1 if the desktop's language is French: the first of $LC_ALL,
   $LC_MESSAGES, $LANG that is set starts with "fr" (as gettext looks;
   the AppImage's AppRun does the same). */
int locale_french(void);

uint8_t *read_file(const char *path, size_t *len);

/* Write len bytes to path (replaced). 0, or -1. */
int write_file(const char *path, const void *data, size_t len);

/* mkdir -p. 0, or -1. */
int make_path(const char *path);

/* Remove path and, for a folder, everything under it. 0, or -1. */
int remove_tree(const char *path);

/* Remove everything inside the folder path, keeping it. */
void empty_dir(const char *path);

/* n UTF-16LE units at s (any alignment; up to a NUL if n < 0) as UTF-8,
   malloc'ed. */
char *utf16le_to_utf8(const void *s, long n);
/* Code point c in UTF-8 at s + n (room for 4 bytes); the new n. */
size_t put_utf8(char *s, size_t n, uint32_t c);

/* s (UTF-8) as UTF-16 code units, NUL-terminated, malloc'ed; *n units
   without the NUL. Bytes that are not UTF-8 are taken as Latin-1. */
uint16_t *utf8_to_utf16le(const char *s, size_t *n);

/* Strict UTF-8 into w (room for size units); -1 on an invalid or
   incomplete sequence, else the number of units. */
long utf8_strict_to_utf16(const uint8_t *s, size_t size, uint16_t *w);

#endif
