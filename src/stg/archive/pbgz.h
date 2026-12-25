#pragma once

#include "core/archive.h"
#include "core/archive/format.h"
#include "stg/crypt.h"

// Reads ZUN's PBGZ archives, PBG4 with ciphers on top, as an
// ARCHIVE_FORMAT.

// Lookup, names and open checks work as in PBG4. An entry that starts with
// "edz" and the letter of one of the game's PBGZ_FILE_KEYS reads decrypted
// with the key of that letter, followed by 4 zero bytes, so that its size
// stays the one in the table.
//
// Example:
// static const PBGZ_FILE_KEYS m_FileKeys = { ... };
// static const ARCHIVE_FORMAT m_Format = PBGZ_FORMAT(&m_FileKeys);
// Then open and mount it as the PBG3 example in stg/archive/pbg3.h does.

#define PBGZ_FILE_KEY_COUNT 8

// The game's key for each letter after an entry's "edz".
typedef struct {
    struct {
        char letter;

        CRYPT_KEY key;
    } kinds[PBGZ_FILE_KEY_COUNT];
} PBGZ_FILE_KEYS;

// Describes the PBGZ archives whose entries take the keys of keys_, a
// const PBGZ_FILE_KEYS *, as an ARCHIVE_FORMAT.
#define PBGZ_FORMAT(keys_)                                                     \
    {                                                                          \
        .lookup = ARCHIVE_LOOKUP_LAST_NOCASE,                                  \
        .read_table = Pbgz_ReadTable,                                          \
        .read_entry = Pbgz_ReadEntry,                                          \
        .context = (keys_),                                                    \
    }

// Reads the table of a PBGZ archive, as PBGZ_FORMAT's read_table.
RESULT Pbgz_ReadTable(READER *archive, ARCHIVE_TABLE *table);

// Reads an entry of a PBGZ archive into out, decrypting it with keys, as
// PBGZ_FORMAT's read_entry.
RESULT Pbgz_ReadEntry(
    READER *archive, const void *keys, const void *data, uint8_t *out,
    size_t size);
