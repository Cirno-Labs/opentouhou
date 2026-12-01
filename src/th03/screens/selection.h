#pragma once

// Owns character selection, serial confirmation fades and page flips.
// Input locks and the curve cycle persist until the opening process resets.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

typedef struct {
    GFX_COLOR palette[16];
    SPRITE_BANK portraits[9];
    SPRITE_BANK question;
    SPRITE_BANK stats;
    SPRITE_BANK extra;
    SPRITE_BANK extras;
    BFNT names;
} SELECTION_ASSETS;

typedef enum {
    SELECTION_STORY,
    SELECTION_VERSUS_CPU,
    SELECTION_TWO_PLAYER,
} SELECTION_KIND;

typedef struct {
    bool sensed;
    bool complete;
    bool cancelled;
} SELECTION_EVENTS;

// Loads both portrait palettes and the selection panels before simulation.
// Partial allocations remain owned by allocator.
RESULT Selection_Load(
    VFS *files, const ALLOCATOR *allocator, SELECTION_ASSETS *out);

// Resets the selection when the opening starts again, including input
// locks and curves.
void Selection_Init(void);
void Selection_Begin(
    const SELECTION_ASSETS *assets, const TEXT_GLYPH gaiji[256],
    SESSION *session, WAIT_CLOCK *clock, SELECTION_KIND kind);
SELECTION_KIND Selection_GetKind(void);
SELECTION_EVENTS Selection_Update(const INPUT_FRAME *input);
