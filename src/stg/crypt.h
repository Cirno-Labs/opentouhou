#pragma once

#include "core/base/types.h"

#include <stdint.h>

// ZUN's block cipher of later games' data: their archives, their data
// files and score.dat.

// Example:
// static const CRYPT_KEY key = { 0x1b, 0x37, 0x40, 0x2800 };
// uint8_t *const plain = Mem_Alloc(size);
// Crypt_Decrypt(data, size, &key, plain);

// The first limit bytes go in blocks of block_size; each byte is xored with
// a key that starts at key and grows by step, and lands on every other byte
// from the block's end backwards, then in the gaps. A last block shorter
// than block_size / 4, an odd last byte and the bytes past limit stay as
// they are.
typedef struct {
    uint8_t key;
    uint8_t step;
    int32_t block_size;
    int32_t limit;
} CRYPT_KEY;

// Decrypts size bytes of data into out, which holds size bytes. data and
// out do not overlap.
void Crypt_Decrypt(
    const uint8_t *data, size_t size, const CRYPT_KEY *key, uint8_t *out);

// Encrypts size bytes of data into out, as Crypt_Decrypt's inverse.
void Crypt_Encrypt(
    const uint8_t *data, size_t size, const CRYPT_KEY *key, uint8_t *out);
