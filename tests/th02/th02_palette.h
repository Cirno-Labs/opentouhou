#pragma once

// Setup helpers over palette.h's public calls, for tests that need a
// deterministic starting palette (usually zeroed) before exercising the
// module under test.

#include "th02/display/video.h"

#include "pc98/zun/palette.h"

static inline void TestPalette_FillColors(const uint8_t value)
{
    for (uint8_t i = 0; i < 16; i++) {
        Palette_SetColor(i, value, value, value);
    }
}

static inline void TestPalette_Zero(void)
{
    Palette_Init(Video_SetDac);
    Palette_SetToneQuiet(0);
    TestPalette_FillColors(0);
}
