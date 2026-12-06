#pragma once

// A fake th03/extra.c. Each call logs its name with Fake_Called;
// Extra_AddSpecial counts in fake_Extra and keeps the first
// FAKE_MAX_SPECIALS attacks it adds. The character strategies are
// empty and the shared helpers do nothing.

#include "th03/extra.h"

#include <stddef.h>
#include <stdint.h>

#define FAKE_MAX_SPECIALS 16

typedef struct {
    uint8_t owner;
    MATH16_VECTOR center;
    uint8_t angle;
    uint8_t mode;
} FAKE_SPECIAL;

typedef struct {
    FAKE_SPECIAL specials[FAKE_MAX_SPECIALS];
    size_t special_count;
} FAKE_EXTRA;

extern FAKE_EXTRA fake_Extra;
