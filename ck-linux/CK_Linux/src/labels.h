/*
 * labels.h - ck-linux's texts in English and French. The interface keeps
 * the CK's text numbers (docs/CARTOGRAPHIE.md, "L'interface") as keys;
 * the texts are ck-linux's own.
 */
#ifndef LABELS_H
#define LABELS_H

/* The language: 1 English, 3 French (the CK's setting "Language"). */
void labels_set_language(int language);
int labels_french(void);

/* Text number id in the language set ("english" if it has none),
   malloc'ed UTF-8. */
char *label(const char *english, int id);

/* A built-in application's name as shown ("&Function": "Fonction" in
   French), malloc'ed UTF-8; NULL if name is not a built-in one. */
char *label_app(const char *name);

#endif
