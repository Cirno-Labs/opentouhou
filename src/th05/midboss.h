#pragma once

#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's midbosses: the stage frame that starts one, its update and
// draw while it runs, the shot hit test, the score bonus and the ring of
// kill sprites it explodes into. One strategy per stage; Stage 6 has none.
// Keeps the original's quirks: a frame's damage keeps only its low byte,
// the fight stops counting as active one frame into its explosion while it
// still updates and draws, and Stage 6's empty midboss still turns active
// at frame 30000, with nothing to end it.

// The runner's state that gameplay reads: whether a midboss holds the
// stage script back.
typedef struct {
    bool active;
} MIDBOSS;

// The phases that every midboss shares: the explosion and its end.
typedef enum {
    MIDBOSS_EXPLODE = 254,
    MIDBOSS_FINISHED = 255,
} MIDBOSS_PHASE;

// The original's 22-byte midboss. damage is the low byte of the frame's
// shot damage, and its draw flashes white while it is nonzero.
typedef struct {
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t start_frame;
    int16_t hp;
    uint8_t sprite;
    uint8_t phase;
    int16_t phase_frame;
    uint8_t damage;
    uint8_t angle;
} MIDBOSS_ACTOR;

static_assert(sizeof(MIDBOSS_ACTOR) == 22);

// One stage's midboss: Midboss_Begin calls begin, and Midboss_Update and
// Midboss_Draw call the others while the fight runs. Input carries the
// player, the bomb, the stage frame and the rank.
typedef struct {
    // Puts the fight's own state in place.
    void (*begin)(void);
    RESULT (*update)(
        MIDBOSS_ACTOR *actor, const BOSS_INPUT *input, MATH16_VECTOR *homing,
        bool *player_hit);
    RESULT (*draw)(
        MIDBOSS_ACTOR *actor, const BFNT_PATTERN_IMAGE patterns[256],
        uint16_t frame, bool scroll_active);
} MIDBOSS_STRATEGY;

// The stage midbosses.
extern const MIDBOSS_STRATEGY g_MidbossStage1;
extern const MIDBOSS_STRATEGY g_MidbossStage2;
extern const MIDBOSS_STRATEGY g_MidbossStage3;
extern const MIDBOSS_STRATEGY g_MidbossStage4;
extern const MIDBOSS_STRATEGY g_MidbossStage5;
extern const MIDBOSS_STRATEGY g_MidbossExtra;

// Whether the Stage 5 midboss last attacked rather than flew. The original
// keeps this in a byte that the stage's boss shares and reads as an angle
// before she writes it.
bool Midboss_Stage5Attacking(void);

// The runner's state, valid between Begin and End.
extern const MIDBOSS *const g_Midboss;

// Starts fresh MAIN state, and clears it all.
void Midboss_Begin(void);
void Midboss_End(void);

// Stops the update and draw and clears HP; keeps active and the rest.
void Midboss_Reset(void);

// Selects the stage's midboss with its start frame, position, velocity, HP
// and sprite while none runs; Stage 6 sets only its start frame.
void Midboss_StartStage(STAGE stage);

// Starts the selected midboss when the stage frame equals its start frame,
// without catch-up.
void Midboss_Activate(uint16_t frame);

// Runs one frame of the midboss. Preserves incoming hit and homing except
// where the fight writes them. Errors permit only End.
RESULT Midboss_Update(
    const BOSS_INPUT *input, MATH16_VECTOR *homing, bool *player_hit);

// Marks the tiles under the midboss, or under its explosion.
void Midboss_Invalidate(void);

// Draws the midboss; frame is the stage frame. Errors permit only End.
RESULT Midboss_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t frame, bool scroll_active);

// Moves the actor by its velocity and keeps its previous position.
void Midboss_Move(MIDBOSS_ACTOR *actor);

// Supplies the angle from the actor to the player.
uint8_t Midboss_Aim(const MIDBOSS_ACTOR *actor, MATH16_VECTOR player);

// Hits the actor with the shots and the bomb in the box of radius,
// playing sound on damage. Supplies the damage.
uint16_t Midboss_Hit(
    const MIDBOSS_ACTOR *actor, const BOSS_INPUT *input, MATH16_VECTOR radius,
    AUDIO_EFFECT sound);

// Hit with damage: stores its low byte, subtracts that from HP and plays
// effect 4.
void Midboss_Damage(
    MIDBOSS_ACTOR *actor, const BOSS_INPUT *input, MATH16_VECTOR radius);

// Adds units of 1280 points, each shown as a number near the actor.
void Midboss_Bonus(const MIDBOSS_ACTOR *actor, uint16_t units);

// Starts the explosion: kill sprite 4, a spark circle of radius and count
// and effect 12.
void Midboss_Explode(MIDBOSS_ACTOR *actor, int16_t radius, uint16_t count);

// Counts the explosion's kill sprites, one every 16 frames, shaking the
// playfield and ending active on its first frame; outside it, resets.
void Midboss_Defeat(MIDBOSS_ACTOR *actor);

// Supplies the VRAM row of y, wrapped into 0..399.
int16_t Midboss_PhysicalY(int16_t y, bool scroll_active);

// Draws a registered pattern with rolling, white when asked; an
// unregistered one draws nothing.
RESULT Midboss_DrawPattern(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t pattern, int16_t left,
    int16_t top, bool white);

// Draws pattern 16 pixels above the actor, white once after damage, which
// it clears.
RESULT Midboss_DrawBody(
    MIDBOSS_ACTOR *actor, const BFNT_PATTERN_IMAGE patterns[256],
    uint16_t pattern, bool scroll_active);

// Draws the explosion ring and advances its angle.
RESULT Midboss_DrawDefeat(
    const MIDBOSS_ACTOR *actor, const BFNT_PATTERN_IMAGE patterns[256],
    bool scroll_active);
