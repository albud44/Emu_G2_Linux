/*
 * noeud.h - the hidraw node of a G2, the virtual one or a real one.
 */
#ifndef NOEUD_H
#define NOEUD_H

#include <stddef.h>

/* The node of a G2 (03f0:2441): under dummy_hcd the virtual one, the
   device the USB bridge plugs; anywhere else a real one. 1 if found. */
int noeud_g2(int virtuelle, char *node, size_t n);

#endif
