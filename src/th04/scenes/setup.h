#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE picture;
    BFNT windows;
    FONTS_TEXT captions[2];
    FONTS_TEXT choices[2][3];
    FONTS_TEXT help[2][9];
} SETUP_ASSETS;

typedef struct {
    bool complete;
    bool bgm_committed;
    bool sound_effects_committed;
    int32_t bgm;
    int32_t sound_effects;
} SETUP_EVENTS;

// Loads the setup picture, windows and compiled text into the caller's OP
// arena. Leaves out empty on failure; the parent releases partial allocations.
RESULT Setup_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SETUP_ASSETS *out);

// Borrows assets, the shared wait clock and input latch until End.
// Starts with FM86 and FM effects selected, independent of stored options.
void Setup_Begin(
    const SETUP_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Samples release and press on opposite sides of one counted wait.
// Commits each mode when its choice window closes. Retains commit flags
// until End. Reports complete after the final fade; the parent applies
// the committed settings.
SETUP_EVENTS Setup_Update(const INPUT_SAMPLE *sample);
void Setup_End(void);
