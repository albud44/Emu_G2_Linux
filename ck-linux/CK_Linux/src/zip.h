/*
 * zip.h - the zip files of the CK's backups, with zlib alone (the CK uses
 * QuaZip).
 */
#ifndef ZIP_H
#define ZIP_H

#include <dirent.h>

/* For scandir: QDir's order, Name | IgnoreCase (also the order HP's CK
   lists a folder in), and the entries QDir lists without
   QDir::Hidden. */
int qdir_order(const struct dirent **a, const struct dirent **b);
int qdir_visible(const struct dirent *e);

/* Put every file under dir (not the hidden ones) into a new zip at path,
   as 0xa8c50 does: names relative to dir, in Windows-1250, each folder
   sorted by name ignoring case, deflated. Returns the number of files, or
   -1 (the zip is then removed). */
int zip_write_dir(const char *path, const char *dir);

/* Unpack the zip at path into dir, as 0x37d80 does (the folders of a name
   are made). Names that would leave dir are refused. Returns the number of
   files, or -1. */
int zip_extract(const char *path, const char *dir);

#endif
