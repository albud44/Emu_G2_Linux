/*
 * depli.h - what is dropped, made into the calculator's objects (depli.c):
 * folders looked through, zips unpacked (nested ones too).
 */
#ifndef DEPLI_H
#define DEPLI_H

/* The objects to send found in the n paths, as a NULL-terminated list
   (valid until depli_fin); what is left out is said by logmsg. */
char **depli(char **paths, int n);

/* The list freed, the temporary folder removed. */
void depli_fin(void);

#endif
