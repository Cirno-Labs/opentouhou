#pragma once

#include "core/archive.h"

// Reads ZUN's PBG4 archives, the data file format of later games, as an
// ARCHIVE_FORMAT.

// Looks names up as PBG3 (stg/archive/pbg3.h) does. An entry's checksum is
// never checked, as in the original. A bad magic, no entries, or a table
// that runs past the end fails the open.
extern const ARCHIVE_FORMAT g_Pbg4Format;

// Adds the entries of an unpacked PBG4 table to out, for formats built on PBG4.
// The last entry's data ends at table_offset.
RESULT Pbg4_AddEntries(
    READER *table, uint32_t entry_count, uint32_t table_offset,
    ARCHIVE_TABLE *out);

// Unpacks an entry that Pbg4_AddEntries added into out, which holds size
// bytes.
RESULT Pbg4_ReadEntry(
    READER *archive, const void *data, uint8_t *out, size_t size);
