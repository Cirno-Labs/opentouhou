#pragma once

#include <stddef.h>
#include <stdint.h>

// Builds PBGZ archives (stg/archive/pbgz.h) for tests, with stg/crypt's
// Crypt_Encrypt and stg/lzss's encoder.

typedef struct {
    const char *name;
    const uint8_t *data;
    size_t size;
} PBGZ_BUILDER_FILE;

// Returns a PBGZ archive of count files, which g_HeapAllocator releases,
// and sets *size: the magic, the encrypted header, each file LZSS-packed,
// then the LZSS-packed, encrypted table. count_bias is added to the
// recorded entry count.
uint8_t *PbgzBuilder_Build(
    const PBGZ_BUILDER_FILE *files, int32_t count, int32_t count_bias,
    size_t *size);
