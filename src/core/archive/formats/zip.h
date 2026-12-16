#pragma once

#include "core/archive/read.h"
#include "core/base/types.h"
#include "core/io/writer.h"

// Reads zip archives as an ARCHIVE_FORMAT, and writes them so that equal
// entries give equal files.

// Sets the largest entry that can be unpacked whole. VFS_STREAM reads
// larger entries with bounded buffers.
#define ZIP_MAX_ENTRY_SIZE ((size_t)256 * 1024 * 1024)

// Reads entries stored or deflated, each checked against its CRC-32; not
// ZIP64, encryption or archives of several parts. A name without the UTF-8
// flag is CP932, as Japanese Windows writes it, or its raw bytes when not
// valid CP932. Names are looked up by the whole path, exactly. An entry's
// Unix mode is the recorded one when it was made on Unix, else 0.
//
// VFS_STREAM reads stored entries from the archive and deflated ones through
// seek checkpoints. The first stream open of an entry checks its size and
// CRC-32 without keeping it whole; later opens reuse that check and the
// checkpoints until the archive closes.
extern const ARCHIVE_FORMAT g_ZipFormat;

// Holds one entry for Zip_Write.
typedef struct {
    const char *name;
    const void *data;
    size_t size;
} ZIP_ENTRY;

// Gives the deflate level for files that are kept, such as cases.
#define ZIP_LEVEL_BEST 9

// Writes entries to out as a zip archive, each one deflated at level, as
// zlib's 1 to 9, with its UTF-8 name and dated 1980-01-01, so that equal
// entries at one level give equal files. Does not close out. Reports
// failure when an entry or the archive is too large for a zip without
// ZIP64.
RESULT Zip_Write(
    WRITER *out, const ZIP_ENTRY *entries, size_t count, int level);
