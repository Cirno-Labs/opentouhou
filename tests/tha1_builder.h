#pragma once

#include "stg/archive/tha1.h"

#include <stddef.h>
#include <stdint.h>

// Builds THA1 archives (stg/archive/tha1.h) for tests, with stg/crypt's
// Crypt_Encrypt and stg/lzss's encoder.

typedef struct {
    const char *name;
    const uint8_t *data;
    size_t size;
    // Stores the data unpacked; otherwise it is LZSS-packed.
    bool raw;
} THA1_BUILDER_FILE;

// Returns a THA1 archive of count files, which g_HeapAllocator releases,
// and sets *size: the encrypted header, each file packed or raw and
// encrypted with its key of keys, then the LZSS-packed, encrypted table.
uint8_t *Tha1Builder_Build(
    const THA1_BUILDER_FILE *files, int32_t count, const THA1_KEYS *keys,
    size_t *size);
