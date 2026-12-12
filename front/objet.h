/*
 * objet.h - what a calculator sends with its Envoi key (recoit.c, envoi.c).
 */
#ifndef OBJET_H
#define OBJET_H

#include <stddef.h>
#include <stdint.h>

/* The name (malloc'ed, UTF-8) and the kind of the object that message m
   carries, NULL if m is not one whole file message (f7). */
char *objet_nom(const uint8_t *m, size_t n, int *kind);

/* What may go to a real G2: an application, a list, a matrix, a note or a
   program. Never settings (kind 0) or an exam mode (0x0b). */
int objet_permis(int kind);

#endif
