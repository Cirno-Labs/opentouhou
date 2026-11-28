#pragma once

// The three recorded demos in the data folder, demo1.rec to demo3.rec:
// 7000 input words each.

#include "core/vfs.h"

#define DEMO_INPUT_COUNT 7000

typedef struct {
    uint16_t keys[DEMO_INPUT_COUNT];
} DEMO_RECORD;

// Reads a demo of exactly 7000 input words.
RESULT Demos_Read(READER *reader, DEMO_RECORD *out);

// Loads the three demos.
RESULT Demos_Load(VFS *files, DEMO_RECORD out[3]);
