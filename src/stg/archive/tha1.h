#pragma once

#include "core/archive.h"
#include "core/archive/format.h"
#include "stg/crypt.h"

// Reads ZUN's THA1 archives, which encrypt their header and entry table and
// compress each entry with LZSS, as an ARCHIVE_FORMAT.

// The header is the magic and three values, encrypted with stg/crypt and
// offset by constants: the table's unpacked and stored sizes and the entry
// count. The table, at the end of the file, is encrypted, then
// LZSS-packed: each entry's name, padded with zeros to a multiple of 4
// bytes, its offset, its unpacked size and an unused value. An entry's
// data runs to the next entry's, or to the table, and is encrypted with
// one of the game's THA1_KEYS, picked by the sum of its name's bytes; it
// is LZSS-packed when its stored size differs from its unpacked size.
//
// Example:
// static const THA1_KEYS m_Keys = { ... };
// static const ARCHIVE_FORMAT m_Format = THA1_FORMAT(&m_Keys);
// READER file;
// MUST(Vfs_Open(vfs, "th10.dat", VFS_STREAM, &file));
// ARCHIVE *archive;
// MUST(Archive_Open(&m_Format, &file, &g_HeapAllocator, &archive));
// Vfs_MountSource(vfs, "", Archive_ToSource(archive, ""), 11);

#define THA1_KEY_COUNT 8

// Holds the key of each entry, by the sum of its name's bytes modulo
// THA1_KEY_COUNT. The keys are the game's own.
typedef struct {
    CRYPT_KEY keys[THA1_KEY_COUNT];
} THA1_KEYS;

// Describes the THA1 archives whose entries take the keys of keys_, a
// const THA1_KEYS *, as an ARCHIVE_FORMAT. Of two entries of one name, the
// lookup finds the later one, and the original the earlier one.
#define THA1_FORMAT(keys_)                                                     \
    {                                                                          \
        .lookup = ARCHIVE_LOOKUP_LAST_NOCASE,                                  \
        .read_table = Tha1_ReadTable,                                          \
        .read_entry = Tha1_ReadEntry,                                          \
        .context = (keys_),                                                    \
    }

// Reads the table of a THA1 archive, as THA1_FORMAT's read_table.
RESULT Tha1_ReadTable(READER *archive, ARCHIVE_TABLE *table);

// Reads an entry and decrypts it with the THA1_KEYS in keys, as
// THA1_FORMAT's read_entry.
RESULT Tha1_ReadEntry(
    READER *archive, const void *keys, const void *data, uint8_t *out,
    size_t size);
