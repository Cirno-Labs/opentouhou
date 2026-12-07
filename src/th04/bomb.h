#pragma once

#include "th04/assets/loaders/sprites.h"
#include "th04/session.h"

#include "core/vfs.h"

typedef struct {
    TRANSITION_MASKS masks;
    SPRITE_BANK picture;
    const PATTERN_BANK *small_patterns;
} BOMB_ASSETS;

typedef enum {
    BOMB_BACKGROUND_CAPTURED,
    BOMB_BACKGROUND_NONE,
    BOMB_BACKGROUND_CURRENT,
} BOMB_BACKGROUND_MODE;

typedef enum {
    BOMB_SCROLL_KEEP,
    BOMB_SCROLL_STOP,
    BOMB_SCROLL_RESUME,
} BOMB_SCROLL_CHANGE;

typedef struct {
    BOMB_SCROLL_CHANGE scroll;
    bool palette_changed;
} BOMB_FRAME_RESULT;

typedef struct {
    bool active;
    BOMB_BACKGROUND_MODE background;
} BOMB;

extern const BOMB *const g_Bomb;

// Loads the selected character's masks and colors-only 384 by 274 picture.
// Borrows a 16 by 16 bank covering global 120/local 92 through Free. Local 92
// must remain unconverted raw five-plane data. Leaves out empty on failure.
RESULT Bomb_Load(
    VFS *files, CHARACTER character, const PATTERN_BANK *small_patterns,
    const ALLOCATOR *allocator, BOMB_ASSETS *out);
void Bomb_Free(BOMB_ASSETS *assets, const ALLOCATOR *allocator);

// Starts fresh MAIN bomb state, borrowing assets until End, before Free.
void Bomb_Begin(const BOMB_ASSETS *assets, CHARACTER character);
void Bomb_End(void);

// Clears active/background only, retaining the clock, stars and palette backup.
void Bomb_ResetStage(void);

// Starts an already guarded Player bomb. Captures the desired background
// immediately after Player returns, before any other actor runs. Player owns
// resources, invincibility, bullet clear, sound, item pull and statistics.
// Requires an inactive bomb and a filled shared random ring before drawing.
void Bomb_Start(void);

// Updates and draws at the original point after stage background rendering.
// Changes Video scroll synchronously. Apply returned scroll before the next
// actor; OR palette_changed into the later palette-show latch. Background
// CAPTURED keeps the captured selector; CURRENT selects the latest desired
// selector. Background is ignored while inactive. Retains hidden star writes.
BOMB_FRAME_RESULT Bomb_UpdateAndDraw(
    uint16_t stage_frame, uint16_t scroll_line);
