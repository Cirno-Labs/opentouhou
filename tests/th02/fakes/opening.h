#pragma once

// A fake th02/screens/opening.c: Opening_Update returns the events the
// test puts in fake_Opening.

#include "th02/screens/opening.h"

typedef struct {
    OPENING_EVENTS events;
} FAKE_OPENING;

extern FAKE_OPENING fake_Opening;
