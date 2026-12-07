#pragma once

// A fake th03/shot_pool.c. Each call logs its name with Fake_Called;
// ShotPool_Add counts in fake_Shots and keeps its pairs. Shots hit nothing.

#include "th03/shot_pool.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    size_t adds;
    uint8_t pairs;
} FAKE_SHOTS;

extern FAKE_SHOTS fake_Shots;
