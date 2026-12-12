/*
 * store.h - each connected calculator's mirror folder
 * (<work folder>/Calculators/<name>/), holding its objects as the
 * calculator sends them, and the messages that send local files. In
 * place of the CK's core, which rewrote them in its own format. See
 * docs/CARTOGRAPHIE.md, "Les formats sans le noyau".
 */
#ifndef STORE_H
#define STORE_H

#include <stddef.h>
#include <stdint.h>

/* <workdir>/Calculators and <workdir>/Content, under their names in the
   language of labels.h ("Calculatrices", "Contenu" in French), made if
   missing, as the CK lays out its work folder (0x657a0). */
void store_init(const char *workdir);

/* The mirror of a calculator called name, emptied, as the CK empties it
   when a calculator connects (0x496e0). */
void *store_calc_new(const char *name);

/* Write the object of a file message (0xf7) from the calculator into
   calc's mirror:
     kind 0 (settings, variables)       <name> as it came
     kind 2 (application)               <name>.hpappdir/: <name>.hpapp,
                                        <name>.hpappnote, <name>.hpappprgm
                                        (its program as sent), its files
     kind 3, 4, 5, 6, 0x0b              <name>.hplist, .hpmat, .hpnote,
                                        .hpprgm (the source as sent),
                                        .hpexammode
     kind 9, 10 (complex, real)         <name>.hpcomplex, .hpreal
                                        (ck-linux's names: the CK keeps
                                        them in calc.hpvars)
   Returns 0, or -1 if the message is dropped. */
int store_receive(void *calc, const uint8_t *msg, size_t size);

/* The file message (0xf7) that sends the local file at path, for a
   calculator speaking protocol (3 for a G2), as the CK builds it
   (0x58a90): malloc'ed, *size bytes, NULL if it cannot be sent. An
   application is its folder, <name>.hpappdir (0x3e6c0). */
uint8_t *store_file_message(const char *path, int protocol, size_t *size);

/* The file message of the local file at path as a restore sends it
   (0x3d0f0): its bytes as they are, kind 0, named with its extension.
   NULL if it cannot be read. */
uint8_t *store_raw_message(const char *path, int protocol, size_t *size);

/* The message of the local file at path in a restore, by its format, as
   it lies in the mirror: what is in HP's format (a compiled program, 7c 61
   8a b2; a note ending with two zero characters, where the cable's has
   one; and settings, lists,
   matrices, exam modes, which are the same in both) goes as it is
   (store_raw_message), as the CK's restore sends it; what is in the
   cable's format (a program's source or binary form, a note without its
   final zero, a complex or a real) goes as an object of its kind
   (store_file_message). A backup of ck-linux's mirror and one of the
   CK's both restore. NULL if it cannot be sent. */
uint8_t *store_restore_message(const char *path, int protocol,
                               size_t *size);

/* The kind of object a local file is sent as, by its extension (see
   store_receive; 2 for a <name>.hpappdir folder); 0x13 for a file inside
   an application's folder; -1 if none. */
int store_kind(const char *path);

/* The message (eb, msg_delete) that deletes on the calculator the object
   whose file in its mirror is path: a program, note, list, matrix, exam
   mode, application, or a file of an application. NULL for anything
   else. */
uint8_t *store_delete_message(const char *path, int protocol, size_t *size);

/* What the tree shows: a list's size (-1 if unknown); a matrix's kind
   (1: a vector of *cols, else *rows by *cols; -1 if unknown). Read in
   the object as the calculator sends it: the same fields as the CK's
   object in memory (list[1]; m[1], m[2], m[3]). */
int store_list_size(void *calc, const char *name);
int store_matrix_size(void *calc, const char *name, int *rows, int *cols);

/* The Content folder (<workdir>/Contenu in French), the CK's local store
   that its content pane shows. */
const char *store_content_dir(void);

/* calc's mirror folder, and emptying it as a restore does (0x451c0). */
const char *store_calc_dir(void *calc);
void store_empty_dir(void *calc);

#endif
