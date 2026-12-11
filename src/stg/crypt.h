#pragma once

#include "core/base/types.h"

#include <stdint.h>

// ZUN's block cipher of later games' data: their archives, their data
// files and score.dat. The first limit bytes go in blocks of block_size.
// Each byte of a block is xored with a key that starts at key and grows
// by step per byte, and lands on every other byte from the block's end
// backwards, then in the gaps between them. A last block shorter than
// block_size / 4, the odd byte of an odd size, and the bytes past limit
// are copied as they are.
//
// Example:
// static const CRYPT_KEY key = { 0x1b, 0x37, 0x40, 0x2800 };
// uint8_t *const plain = Mem_Alloc(size);
// Crypt_Decrypt(data, size, &key, plain);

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
