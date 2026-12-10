#pragma once

#include "th04/audio.h"
#include "th04/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

typedef struct {
    bool active;
} MIDBOSS;

typedef enum {
    MIDBOSS_EXPLODE = 254,
    MIDBOSS_FINISHED = 255,
} MIDBOSS_PHASE;

typedef struct {
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t start_frame;
    int16_t hp;
    uint8_t sprite;
    uint8_t phase;
    int16_t phase_frame;
    uint8_t damaged;
    uint8_t angle;
} MIDBOSS_ACTOR;

static_assert(sizeof(MIDBOSS_ACTOR) == 22);

// One stage's midboss: Midboss_Begin calls begin, and Midboss_Update and
// Midboss_Draw call the others while the fight is active.
typedef struct {
    // Puts the fight's own state in place; Extra has none and leaves it null.
    void (*begin)(void);
    RESULT (*update)(
        MIDBOSS_ACTOR *actor, MATH16_VECTOR player, bool bombing,
        bool scroll_active, uint16_t frame, MATH16_VECTOR *homing,
        bool *player_hit);
    RESULT (*draw)(
        MIDBOSS_ACTOR *actor, const BFNT_PATTERN_IMAGE patterns[256],
        uint16_t frame, bool scroll_active);
} MIDBOSS_STRATEGY;

extern const MIDBOSS_STRATEGY g_MidbossStage1;
extern const MIDBOSS_STRATEGY g_MidbossStage2;
extern const MIDBOSS_STRATEGY g_MidbossStage3;
extern const MIDBOSS_STRATEGY g_MidbossStage4;
extern const MIDBOSS_STRATEGY g_MidbossExtra;

extern const MIDBOSS *const g_Midboss;

void Midboss_Begin(void);
void Midboss_End(void);

// Disables dispatch and clears HP, retaining all other actor/pattern state.
void Midboss_Reset(void);

// Requires inactive dispatch. Installs only the source stage setup fields,
// retaining unspecified state without an implicit Reset.
void Midboss_StartStage(STAGE stage);

// Stores zero without changing dispatch. Equality at wrapped frame zero
// can still activate the selected variant.
void Midboss_ClearStartFrame(void);

// Checks equality without catch-up. Null variants on Stages 5/6 still
// become active and invalidate at frame 60000.
void Midboss_Activate(uint16_t frame);

// Runs complete updates and synchronous real actor calls. Preserves incoming
// hit and homing except where the source writes them. Commit both outputs
// immediately on return, before any later actor. Errors retain preceding
// effects and permit only End afterward.
RESULT Midboss_Update(
    MATH16_VECTOR player, bool bombing, bool scroll_active, uint16_t frame,
    MATH16_VECTOR *homing, bool *player_hit);
void Midboss_Invalidate(void);

// Borrows current bindings for this call. Clears damage and advances the
// defeat angle at their original late draw points, including repeated calls.
// Reports missing patterns, an unowned Stage 2 sprite selection or a
// single-wrap row outside 0..399 at its actual use. Retains preceding
// mutations and permits only End afterward.
RESULT Midboss_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t frame, bool scroll_active);

// Moves the actor by its velocity and keeps its previous position.
void Midboss_Move(MIDBOSS_ACTOR *actor);

// Counts a frame of the current phase.
void Midboss_Advance(MIDBOSS_ACTOR *actor);

// Supplies the angle from the actor to the player.
uint8_t Midboss_Aim(const MIDBOSS_ACTOR *actor, MATH16_VECTOR player);

// Supplies the shot damage on the actor and plays sound when it is hit.
int16_t Midboss_Hit(
    const MIDBOSS_ACTOR *actor, MATH16_VECTOR radius, AUDIO_EFFECT sound,
    bool bombing, uint16_t frame);

// Adds units of 1280 points, each shown as a number near the actor.
void Midboss_Bonus(const MIDBOSS_ACTOR *actor, uint16_t units);

// Supplies the VRAM row of y, wrapped into 0..399.
int16_t Midboss_PhysicalY(int16_t y, bool scroll_active);

// Runs the explosion until its last sprite, or resets outside it.
void Midboss_Defeat(MIDBOSS_ACTOR *actor);

// Draws a registered pattern, white when asked.
RESULT Midboss_DrawPattern(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t pattern, int16_t left,
    int16_t top, bool white);

// Draws the explosion ring and advances its angle.
RESULT Midboss_DrawDefeat(
    const MIDBOSS_ACTOR *actor, const BFNT_PATTERN_IMAGE patterns[256],
    bool scroll_active);

// Draws pattern 256 units above the actor, white once after damage.
RESULT Midboss_DrawBody(
    MIDBOSS_ACTOR *actor, const BFNT_PATTERN_IMAGE patterns[256],
    uint16_t pattern, bool scroll_active);
