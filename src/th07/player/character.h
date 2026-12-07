#pragma once

#include "th07/anm.h"
#include "th07/effect_pool.h"
#include "th07/player/shot_type.h"
#include "th07/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the player: its movement, its death and respawn, its shots, its bomb
// (bomb.h) and the Supernatural Border. Tests its shots and bomb against
// enemies, and enemy bullets and lasers against the player. The shot types
// come from SHT files (shot_type.h). The movement, the shots and the timers
// run at GameTime_GetSpeed. Player_AddCherry fills the cherry plus that starts
// the Border. The sprite scripts of the shots are part of the simulation: a
// shot ends with its script. Drawing comes with graphics.

#define PLAYER_OPTION_COUNT 2
#define PLAYER_LASER_BOX_COUNT 16

typedef enum {
    PLAYER_ALIVE = 0,
    PLAYER_RESPAWNING = 1,
    PLAYER_DYING = 2,
    // Holds after a respawn, through every frame of a bomb, and for 40
    // frames after the Border.
    PLAYER_INVULNERABLE = 3,
    PLAYER_IN_BORDER = 4,
} PLAYER_STATE;

typedef enum {
    PLAYER_BORDER_NONE = 0,
    PLAYER_BORDER_RUNNING = 1,
    PLAYER_BORDER_PENDING = 2, // starts once the player can take it
} PLAYER_BORDER;

typedef enum {
    PLAYER_OPTIONS_NONE = 0, // before the first add
    PLAYER_OPTIONS_OUT = 1, // the lasers fire
    PLAYER_OPTIONS_SLIDING_IN = 2,
    PLAYER_OPTIONS_IN = 3, // the trail lasers fire
    PLAYER_OPTIONS_SLIDING_OUT = 4,
} PLAYER_OPTIONS;

// Tells what a box touched in Player_CheckHit and Player_CheckGraze.
typedef enum {
    PLAYER_CONTACT_NONE = 0,
    PLAYER_CONTACT_BOX = 1, // the hitbox, or the graze area
    PLAYER_CONTACT_CLEARED = 2, // a clear area
} PLAYER_CONTACT;

// Holds a box of the trail laser that damages enemies. The box is unused
// while size.x is 0 or less.
typedef struct {
    VEC3 pos;
    VEC3 size;
    int32_t damage; // dealt to each enemy that the box touches, per frame
    int32_t damage_dealt;
} PLAYER_LASER_BOX;

typedef struct PLAYER {
    ANM_VM vm;
    ANM_VM option_vms[PLAYER_OPTION_COUNT];
    VEC3 pos;

    // Holds the boxes that enemy bullets and items test. The sizes are
    // half sizes: a box runs from pos - size to pos + size.
    struct {
        VEC3 hitbox_size;
        VEC3 graze_size;
        VEC3 collect_size; // 12, 12, 5
        VEC3 hitbox_min;
        VEC3 hitbox_max;
        VEC3 graze_min;
        VEC3 graze_max;
        VEC3 collect_min;
        VEC3 collect_max;
    } box;

    struct {
        // Scale the movement during some bombs, else 1.
        float speed_scale_x;
        float speed_scale_y;
        float last_x; // the horizontal move of the last frame
        float delta_x; // last_x at the game speed
        bool focused;
    } move;

    struct {
        PLAYER_STATE value;
        // Counts the frames of the death and the respawn, and counts down
        // the frames of PLAYER_INVULNERABLE and PLAYER_IN_BORDER.
        TIMER timer;
        // Counts down the frames left to bomb while dying. The death
        // happens at 0.
        int32_t bomb_window;
        int32_t respawn_clear_frames; // of clearing every bullet, from 60
        TIMER border_length; // the timer when the Border started
        int32_t bomb_cooldown; // 40 after the Border
        bool bomb_started; // set as a bomb starts, until the bomb clears it
    } state;

    PLAYER_BORDER border_state;
    // Holds the ITEM_TYPE of the clear area that the last hit test touched.
    // The hit tests set it to ITEM_STAR first.
    int32_t clear_item;

    struct {
        PLAYER_OPTIONS state;
        TIMER timer;
        VEC3 pos[PLAYER_OPTION_COUNT];
    } options;

    struct {
        PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
        // Counts the frames of a burst of shots: -1 when idle, started
        // while the shot button is held, and stopped after 30 frames.
        TIMER fire_timer;
        // Counts the hits on enemies. An effect bursts every few hits.
        uint8_t hit_counter;
        PLAYER_LASER lasers[PLAYER_LASER_COUNT];
        float aim_angle; // that aimed shots fly at
    } shots;

    // Hold the positions that the homing shots and the shots that fire at
    // a target go to. The player update resets them to -999, -999 and
    // target_found to false, and the enemy update sets them. An x of -100
    // or less means no target.
    VEC3 homing_target;
    VEC3 aim_target;
    bool target_found;

    // The player update clears the boxes at the start of each frame, and
    // the trail laser sets those that act in that frame. Enemies test them
    // after the damage boxes of the bomb.
    PLAYER_LASER_BOX laser_boxes[PLAYER_LASER_BOX_COUNT];

    // Hold the effects that follow the player: while focused, through a
    // bomb, and through the Border.
    struct {
        EFFECT *focus;
        EFFECT *bomb_aura;
        EFFECT *border;
    } effects;

    // Hold the shot types of g_Session->run.shot_index, unfocused and
    // focused, from the add of the player to its removal.
    SHOT_TYPE shot_type;
    SHOT_TYPE shot_type_focused;
} PLAYER;

// Holds what the player asks of the bullets and items in the current
// frame.
typedef struct {
    // Clears every bullet, in each of the 60 frames after a respawn.
    bool clear_bullets;
    // Collects every item, as the bomb button breaks the Border.
    bool collect_items;
    // Drops the items of a death at drop_pos, as the bomb window closes.
    bool drop_items;
    bool last_life; // with no life left, which drops full power items
    VEC3 drop_pos;
    // Opens the continue menu: the player respawns with no life left.
    bool out_of_lives;
} PLAYER_RESULT;

extern const PLAYER *const g_Player;

// Adds the update element (priority 8), which runs calc, and the draw elements
// (priorities 6 and 8), and resets g_Player. calc runs Player_UpdateState,
// applies its result and runs Player_UpdateMove. Adding loads both shot types
// of g_Session->run.shot_index, and fails when one does not load. It loads the
// sprites of the character, except on the next stage, which keeps them. It then
// places the player at the bottom of the play area, respawning, which starts
// the Border when the cherry plus is full.
RESULT Player_Register(CHAIN_STATUS (*calc)(void *arg));

// Runs the first step of the player update: the bomb, the
// death and respawn, and the state timers. Returns what the player asks of
// the bullets and items in this frame, to apply before Player_UpdateMove.
PLAYER_RESULT Player_UpdateState(void);

// Runs the second step of the player update: moves the player by
// the input, then moves its shots and fires.
void Player_UpdateMove(void);

// Removes the three elements and releases the shot types. Releases the
// sprites of the character, except in the scenes that keep them.
void Player_Remove(void);

// Returns the angle from pos to the player, or pi / 2 when they coincide.
float Player_GetAngleFrom(VEC3 pos);

// Tests the box of size centered on pos, an enemy bullet or an enemy.
// Returns PLAYER_CONTACT_CLEARED when the box touches a clear area, and
// sets clear_item to its item, else PLAYER_CONTACT_BOX when it touches the
// hitbox, else PLAYER_CONTACT_NONE. A touch of the hitbox marks
// REPLAY_EVENT_HIT, breaks a running Border, and kills the player when it
// is PLAYER_ALIVE, but returns PLAYER_CONTACT_BOX in every state.
PLAYER_CONTACT Player_CheckHit(VEC3 pos, VEC3 size);

// Is like Player_CheckHit, with the box grown by 20 on each side, and
// grazes instead of killing. The clear areas test the box before it grows.
// A touch of the hitbox returns PLAYER_CONTACT_NONE while the player is
// dying or respawning.
PLAYER_CONTACT Player_CheckGraze(VEC3 pos, VEC3 size);

// Tests a laser: the box of size centered on pos, turned by angle around
// origin. A touch of the hitbox marks REPLAY_EVENT_HIT, breaks a running
// Border, and kills the player when it is PLAYER_ALIVE. Otherwise, with
// can_graze, a box within 48 pixels of the hitbox grazes it, except while
// the player is dying or respawning.
void Player_CheckLaserHit(
    VEC3 pos, VEC3 size, VEC3 origin, float angle, bool can_graze);

// Returns whether the box of size centered on pos touches the collect box
// while the player is alive, invulnerable or in the Border.
bool Player_TouchesCollectBox(VEC3 pos, VEC3 size);

// Starts the Border for 540 frames. During a bomb, a dialogue, a respawn,
// invulnerability, or a death past the bomb window, it is left pending
// instead; a death within the window breaks it at once.
void Player_StartBorder(void);

// Ends the Border: adds 10000 to the cherry and its maximum, scores 10
// times the cherry, and makes the player invulnerable for 40 frames.
void Player_EndBorder(void);

// Adds amount to the cherry, up to its maximum. Outside the Supernatural
// Border, a gain also fills the plus, and a plus that reaches 50000
// starts the Border. A cherry that this fills shows the full popup.
void Player_AddCherry(int32_t amount);

// Player_AddCherry without the plus.
void Player_AddCherryNoPlus(int32_t amount);

// Returns whether the bomb runs.
bool Player_IsBombing(void);

// Aims the homing shots at pos.
void Player_SetHomingTarget(VEC3 pos);

// Returns Player_CalcShotDamage for the player.
int32_t Player_CalcDamage(VEC3 pos, VEC3 size, bool *hit_by_bomb);

// Aims the aimed shots at pos.
void Player_SetAimTarget(VEC3 pos);

// Marks that a boss gave the targets this frame, which keeps the lower
// enemies from taking them.
void Player_MarkTargetFound(void);
