#pragma once

// A fake th03/assets/loaders/pictures.c. Each call logs its name with
// Fake_Called. Pictures_Load counts in fake_Pictures, keeps the last path
// and returns a picture of fake_Pictures' size with no pixels; a palette
// loads black.

#include "th03/assets/loaders/pictures.h"

#include <stddef.h>
#include <stdint.h>

#define FAKE_PATH_SIZE 64

typedef struct {
    int32_t width;
    int32_t height;
    size_t loads;
    char path[FAKE_PATH_SIZE];
} FAKE_PICTURES;

extern FAKE_PICTURES fake_Pictures;
