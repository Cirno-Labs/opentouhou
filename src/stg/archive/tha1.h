#pragma once

#include "core/archive.h"
#include "core/archive/format.h"
#include "stg/crypt.h"

// Reads ZUN's THA1 archives, which encrypt their header and entry table and
// compress each entry with LZSS, as an ARCHIVE_FORMAT.

// An entry is encrypted with one of the game's THA1_KEYS, picked by the sum
// of its name's bytes, and LZSS-packed when its stored size differs from
// its unpacked size.
//
// Example:
// static const THA1_KEYS m_Keys = { ... };
// static const ARCHIVE_FORMAT m_Format = THA1_FORMAT(&m_Keys);
// Then open and mount it as the PBG3 example in stg/archive/pbg3.h does.

#define THA1_KEY_COUNT 8

// The game's keys, picked by an entry name's byte sum modulo THA1_KEY_COUNT.
typedef struct {
    CRYPT_KEY keys[THA1_KEY_COUNT];
} THA1_KEYS;

// Describes the THA1 archives whose entries take the keys of keys_, a
// const THA1_KEYS *, as an ARCHIVE_FORMAT. Of two entries with one name,
// the lookup finds the later one, where the original finds the earlier.
#define THA1_FORMAT(keys_)                                                     \
    {                                                                          \
        .lookup = ARCHIVE_LOOKUP_LAST_NOCASE,                                  \
        .read_table = Tha1_ReadTable,                                          \
        .read_entry = Tha1_ReadEntry,                                          \
        .context = (keys_),                                                    \
    }

// Reads the table of a THA1 archive, as THA1_FORMAT's read_table.
RESULT Tha1_ReadTable(READER *archive, ARCHIVE_TABLE *table);

// Reads an entry of a THA1 archive into out, decrypting it with keys, as
// THA1_FORMAT's read_entry.
RESULT Tha1_ReadEntry(
    READER *archive, const void *keys, const void *data, uint8_t *out,
    size_t size);
