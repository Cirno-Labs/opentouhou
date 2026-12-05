#pragma once

// A fake th03/shots.c. Each call logs its name with Fake_Called;
// Shots_Add counts in fake_Shots and keeps its pairs. Shots hit nothing.

#include "th03/shots.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    size_t adds;
    uint8_t pairs;
} FAKE_SHOTS;

extern FAKE_SHOTS fake_Shots;
