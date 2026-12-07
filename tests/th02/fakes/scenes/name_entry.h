#pragma once

// A fake th02/scenes/name_entry.c: the name entry completes when the test
// sets fake_NameEntry.complete, and queues a save when it sets
// fake_NameEntry.save_section.

#include "th02/scenes/name_entry.h"

typedef struct {
    bool complete;
    bool save_section;
} FAKE_NAME_ENTRY;

extern FAKE_NAME_ENTRY fake_NameEntry;
