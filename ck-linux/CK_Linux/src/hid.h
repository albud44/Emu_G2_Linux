/*
 * hid.h - the HP Primes on hidraw: G1 (03f0:0441, and 03f0:1541 for which
 * the CK makes the same transport and today's G1 firmware announces) and
 * G2 (03f0:2441), as udev/70-hp-prime.rules gives the user access to them.
 */
#ifndef HID_H
#define HID_H

#include <stddef.h>

/* The hidraw nodes of HP Primes ("/dev/hidraw6"), at most max, and their
   product ids. */
int hid_list(char (*nodes)[32], int *pids, int max);

/* Open node for reading and writing and lock it (flock, exclusive): a
   prime-emu that holds it, or a second ck-linux, keeps it, and two
   programs on one G2 froze it (2026-10-22). The report lengths, without
   report id, from its report descriptor. The fd, or -1. */
int hid_open(const char *node, size_t *rin, size_t *rout);

/* Write a report of n bytes (report id 0 first, as hidraw wants it).
   0, or -1. */
int hid_write(int fd, const unsigned char *report, size_t n);

#endif
