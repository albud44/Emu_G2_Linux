/*
 * prog.h - what a program file is sent as (the payload of its 0xf7), as
 * the CK sends it, without the CK's core. See docs/CARTOGRAPHIE.md, "Les
 * formats sans le noyau".
 */
#ifndef PROG_H
#define PROG_H

#include <stddef.h>
#include <stdint.h>

/* The bytes that send the program file d (size bytes: a .hpprgm or a
   .hpappprgm), malloc'ed, *n bytes; NULL if it cannot be sent.
   - empty, or 00 00 as a calculator sends it: 00 00, no program;
   - HP's format (7c 61 8a b2, a compiled program): what 0x173ad0 gives,
     its only function's source with a final zero, else the binary form
     (00 00 66 f3 e3 2b...) for several functions or resources;
   - the binary form itself, as a calculator sends it: as it is;
   - else text, read as 0x3d560 reads it, sent as UTF-16 up to its first
     zero, then a zero: the source as a calculator sends it reads back
     the same. NULL for invalid UTF-8, where the CK would send its own
     error message as the program, and for a text that is empty. */
uint8_t *prog_cable(const uint8_t *d, size_t size, size_t *n);

/* How a program file holds its text. */
enum { PROG_UTF8, PROG_UTF16, PROG_HP, PROG_CABLE };

/* The source of program file d to edit, as UTF-8, malloc'ed: of a mirror's
   file (cable: UTF-16 up to its zero, as the calculator sends it), else of
   a local file read as prog_cable reads it; *format, how it held it. NULL
   for the binary form (several functions or resources), which is not one
   text, or a file that cannot be read. */
char *prog_source(const uint8_t *d, size_t size, int cable, int *format);

/* The bytes of a program file holding s (UTF-8) in format: UTF-8 as it is
   (a compiled program becomes its source in UTF-8), UTF-16 little-endian
   after a BOM, or as the calculator sends it. malloc'ed, *n bytes. */
uint8_t *prog_encode(const char *s, int format, size_t *n);

#endif
