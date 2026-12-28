#pragma once

// The player's bomb: its three per-shot-type animations, invalidation and
// the assets they draw from.

#include "th02/assets/loaders/sprite_assets.h"
#include "th02/playfield.h"

typedef struct {
    int16_t frame;
    int16_t circle_frame;
    int16_t circle_done;
    ENTITY_POINT center;
    int16_t page_scroll[2];
    ENTITY_POINT columns[50];
    ENTITY_POINT particles[32];
    uint8_t ages[50];
    uint8_t stage_bombs;
    uint8_t active;
    uint8_t tile_modes[3];
    uint8_t row;
    uint8_t color_zero[3];
    uint8_t color_three[3];
} BOMB;

extern const BOMB *const g_Bomb;

// One shot type's bomb after the opening circle.
typedef struct {
    // Runs one frame; returns whether the bomb ended.
    bool (*update)(
        BOMB *bomb, const BOMB_ASSETS *assets, uint8_t *slowdown,
        bool reduce_effects, const uint8_t *transition_tail,
        bool fix_transition_overread);
    // On this frame and the next, Invalidate marks the whole background.
    int16_t restore_frame;
} BOMB_STRATEGY;

// The three shot types' bombs.
extern const BOMB_STRATEGY g_BombMobility;
extern const BOMB_STRATEGY g_BombDefense;
extern const BOMB_STRATEGY g_BombAttack;

// Resets the bomb once per process; later stages keep the animation history.
void Bomb_Init(void);

// Clears only the active flag and the stage bomb count.
void Bomb_BeginStage(void);

// Starts a bomb, keeping particle ages and positions; requires a nonzero
// bomb count, which decrements with byte wrap. Returns whether it started.
bool Bomb_Activate(void);

// Invalidates the tiles under the previous circle frame.
void Bomb_Invalidate(const BOMB_ASSETS *assets);

// Runs one bomb frame; returns whether it ended. Unless
// fix_transition_overread, transition_tail holds the 72 bytes retail reads past
// its table.
bool Bomb_Update(
    const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
    const uint8_t *transition_tail, bool fix_transition_overread);

// Draws, or with erase invalidates, 64 points of the circle of radius
// around the bomb's center.
void Bomb_Circle(
    const BOMB_ASSETS *assets, int16_t scroll, int16_t radius,
    uint8_t first_angle, bool erase, uint8_t color);

// Adds two particles at random spots and draws every live one, aging them
// on every fourth frame.
void Bomb_Particles(
    const BOMB_ASSETS *assets, int16_t scroll_line, uint8_t color);

// Draws transition image (frame - 1) / 2 in color. Image 15 is
// transition_tail, which fix_transition_overread skips.
void Bomb_Transition(
    const BOMB_ASSETS *assets, int16_t scroll_line,
    const uint8_t *transition_tail, bool fix_transition_overread,
    uint8_t color);

// Draws the illustration at left and top, rolled by the page scroll.
void Bomb_PutIllustration(
    const BOMB_ASSETS *assets, int16_t scroll, int16_t left, int16_t top);

// Fills a column at left from the playfield top down to bottom, ending in
// the rows of the last particle cel.
void Bomb_Smear(
    const BOMB_ASSETS *assets, int16_t scroll, int16_t left, int16_t bottom,
    uint8_t color);
