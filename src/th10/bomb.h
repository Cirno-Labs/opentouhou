#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the bomb of each character, the same for its three shot types: a
// sprite of bullet.anm rising from the player that damages the enemies and
// cancels the bullets and lasers in its radius while its script runs.

// Holds a character's bomb: its script of bullet.anm, how far it rises a
// frame and the damage it deals to a boss outside its radius. th08's bombs
// need code of their own per character; th10's differ only in this data.
// The original's bombs draw nothing of their own: their sprites draw in
// the layers of the ANM lists.
typedef struct {
    int32_t script;
    float rise;
    int32_t far_boss_damage;
    int32_t far_card_damage; // outside the radius, late in a spell card
} BOMB_STRATEGY;

typedef struct {
    bool running;
    const BOMB_STRATEGY *strategy; // of the running bomb
    ANM_ID vm;
    VEC3 pos; // in the play area, rising from the player's
    float radius; // 32 as it starts, then the y scale of its sprite
    FRAME_TIMER timer; // since it started
    // It started 60 frames or more into a spell card.
    bool late_in_card;
} BOMB;

// Holds what a call asks of the player. The bomb sets no invulnerability:
// the player picks it, 270 frames alive and 200 in the window after a hit.
typedef struct {
    bool started; // by Bomb_Start
    bool stopped; // by Bomb_Update, in the frame that the bomb stops
} BOMB_RESULT;

// Each character's bomb.
extern const BOMB_STRATEGY g_BombReimu;
extern const BOMB_STRATEGY g_BombMarisa;

extern const BOMB *const g_Bomb;

// Clears the bomb, as Bomb_Register does first.
void Bomb_Reset(void);

// Adds the update element (calc priority 17), with no bomb running. The
// original's draw element draws nothing and is left out.
RESULT Bomb_Register(void);

// Removes the element and stops the bomb, whose sprite stays to the
// removal of bullet.anm.
void Bomb_Remove(void);

// Starts the bomb of g_Session->run.character at player_pos: its sprite
// and its sound. Loses the spell card's capture and takes 128 from the
// rank. Does nothing while a bomb runs.
BOMB_RESULT Bomb_Start(VEC3 player_pos);

// Runs the bomb for a frame: once its sprite is gone it stops; else it
// rises at the character's speed, or at 0.5 in some of the last spell
// cards, takes its radius from the sprite's y scale and cancels the
// bullets and lasers within it, into items outside a spell card.
BOMB_RESULT Bomb_Update(void);

// Returns the damage the running bomb deals this frame to an enemy at
// pos, which a boss raises.
int32_t Bomb_CalcDamage(VEC3 pos);
