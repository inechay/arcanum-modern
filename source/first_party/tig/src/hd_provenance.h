#ifndef TIG_HD_PROVENANCE_H
#define TIG_HD_PROVENANCE_H
#include <stdio.h>
#include "tig/database.h"
#include "tig/file.h"
/* A cold proof may scan this many names per directory or DAT. */
#define HD_MAX_PROVENANCE_ENTRIES 65536U
typedef uint64_t HdStamp[6]; /* device, inode, byte length, ctime sec/ns, archive member */
bool hd_file_stamp(TigFile *stream, HdStamp out);
TigFile *hd_verified_open(const char *logical, const HdStamp expected);
FILE *hd_database_stream(TigDatabaseFileHandle *handle, int *member);
bool hd_loose_unique(char *resolved, const char *logical, FILE *winner);
#endif
