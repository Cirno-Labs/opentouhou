#pragma once

#include "th04/assets/loaders/sprite_assets.h"
#include "th04/session.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

typedef struct {
    TRANSITION_MASKS masks;
    SPRITE_BANK picture;
    const BFNT_PATTERN_BANK *small_patterns;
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

// A star of the bomb's star field, in playfield units.
typedef struct {
    MATH16_VECTOR center;
    uint8_t angle;
    uint8_t speed;
} BOMB_STAR;

// One character's bomb: its .BB mask and portrait, its colors and how its
// stars and circles move.
typedef struct {
    const char *mask_path;
    const char *picture_path;
    uint8_t mask_color;
    uint8_t frame_color;
    uint8_t circle_color;
    uint8_t star_color;
    // Sets the angle and speed of a star at a random spot, and may move it.
    void (*init_star)(BOMB_STAR *star);
    // Moves star i back in once it leaves the playfield.
    void (*wrap_star)(BOMB_STAR *star, size_t i);
    // Adds circles to the effect pool on every fourth frame past 80.
    void (*add_circles)(uint8_t frame, uint16_t stage_frame);
} BOMB_STRATEGY;

// The two characters' bombs.
extern const BOMB_STRATEGY g_BombReimu;
extern const BOMB_STRATEGY g_BombMarisa;

extern const BOMB *const g_Bomb;

// Loads the selected character's masks and colors-only 384 by 274 picture.
// Borrows a 16 by 16 bank covering global 120/local 92. Local 92 must
// remain unconverted raw five-plane data. The allocator keeps all storage,
// including partial loads.
RESULT Bomb_Load(
    VFS *files, CHARACTER character, const BFNT_PATTERN_BANK *small_patterns,
    const ALLOCATOR *allocator, BOMB_ASSETS *out);

// Starts fresh MAIN bomb state, borrowing assets until End.
void Bomb_Begin(const BOMB_ASSETS *assets, CHARACTER character);
void Bomb_End(void);

// Clears active/background only, retaining the clock, stars and palette backup.
void Bomb_ResetStage(void);

// Starts an already guarded Player bomb. Captures the desired background
// immediately after Player returns, before any other actor runs. Player owns
// resources, invincibility, bullet clear, sound, item pull and statistics.
// Requires an inactive bomb and a filled shared random ring before drawing.
void Bomb_Start(void);

// Updates and draws after the stage background. Apply the returned scroll
// before the next actor, and OR palette_changed into the later
// palette-show latch.
BOMB_FRAME_RESULT Bomb_UpdateAndDraw(
    uint16_t stage_frame, uint16_t scroll_line);
