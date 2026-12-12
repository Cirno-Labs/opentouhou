#pragma once

#include "th08/anm.h"
#include "th08/effect_pool.h"
#include "th08/player/shot_type.h"
#include "th08/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the player: its movement, focus and team switch, death and respawn,
// its hit areas and its hold on the gauge. Tests enemy bullets and lasers
// against the player; the shot types come from SHT files (shot_type.h).

// The player's ANM numbers its sprites and scripts from here.
#define PLAYER_FIRST_SCRIPT 0x300
#define PLAYER_AREA_COUNT 0xc0
#define PLAYER_HISTORY_COUNT 16

typedef enum {
    PLAYER_ALIVE = 0,
    PLAYER_RESPAWNING = 1,
    PLAYER_DYING = 2,
    // Holds for 240 frames after a respawn, and through every frame of a
    // bomb.
    PLAYER_INVULNERABLE = 3,
} PLAYER_STATE;

// Tells what a box touched in Player_CheckHit and Player_CheckGraze.
typedef enum {
    PLAYER_CONTACT_NONE = 0,
    PLAYER_CONTACT_BOX = 1, // the hitbox, or the graze box
    PLAYER_CONTACT_CLEARED = 2, // a hit area
} PLAYER_CONTACT;

// Holds a hit area, which clears the enemy bullets that it touches, or a
// bomb hitbox, which damages enemies: a circle while radius is set, else a
// box of width by height turned by angle. Each frame the sizes grow by
// their growths and frames_left counts down; the area ends as it reaches
// 0, and never while it is below 0.
typedef struct {
    float x;
    float y;
    float radius;
    float radius_growth;
    float width;
    float height;
    float width_growth;
    float height_growth;
    float angle;
    int32_t frames_left;
    int32_t item; // the ITEM_TYPE that a cleared bullet leaves, or -1
    int32_t damage; // dealt by a bomb hitbox
    int32_t hits;
    int32_t max_damage; // all that a bomb hitbox deals, when above 0
    // Deals damage on frames where frames_left % damage_interval is 0.
    int32_t damage_interval;
    bool active;
    // Set on the boxes that burst no sparks: those of trail lasers, of
    // Reimu's orbs and of Marisa's sparks.
    bool laser;
} PLAYER_AREA;

typedef struct PLAYER {
    ANM_VM vm;
    VEC3 pos;
    VEC3 history[PLAYER_HISTORY_COUNT]; // the positions it moved to, newest
                                        // first

    // Holds the boxes that enemy bullets and items test. The sizes are
    // half sizes: a box runs from pos - size to pos + size.
    struct {
        VEC3 hitbox_size;
        VEC3 graze_size;
        VEC3 collect_size;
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
        float last_x; // the move of the last frame
        float last_y;
        VEC3 delta; // last_x and last_y at the game speed
        // 0 still, 1 up, 2 down, 3 left, 4 right, then up left, up right,
        // down left and down right.
        int32_t direction;
        // 2 until the first frame of input, then whether Focus is held.
        uint8_t focused;
        int32_t focus_frames; // since focused last changed
    } move;

    // Set while the youkai of the team is in front, clear while the human
    // is. Holding Focus for 7 frames puts the youkai in front, releasing it
    // for 7 the human; a character alone keeps its own.
    bool youkai;

    struct {
        PLAYER_STATE value;
        // Counts the frames of the death and the respawn, and counts down
        // the frames of PLAYER_INVULNERABLE.
        TIMER timer;
        // Counts down the frames left to bomb: while dying, the death
        // happens at 0. Alive, the window of the shot type, which a bomb
        // needs.
        int32_t bomb_window;
        int32_t respawn_clear_frames; // of clearing every bullet, from 60
        int32_t bomb_cooldown;
        // Set as a bomb starts, through the bomb, until a frame after it in
        // which no bomb starts.
        bool bomb_started;
        // Set while the bomb window of a death runs: a bomb then starts as
        // the other character's Last Word.
        bool last_word_ready;
        // Set by a hit in a Last Spell, which opens a window of 2 frames:
        // the dissolve bomb starts on its own as the window reaches 1.
        bool dissolve_pending;
    } state;

    // Holds the ITEM_TYPE of the hit area that the last hit test touched.
    // The hit tests set it to 6 first.
    int32_t clear_item;

    PLAYER_AREA bomb_hitboxes[PLAYER_AREA_COUNT];
    PLAYER_AREA hit_areas[PLAYER_AREA_COUNT];

    // Holds the counters of the gauge's drift, which starts once focus has
    // held for 30 frames: firing moves it towards the side in front,
    // faster the longer it fires, and 30 frames without firing let it
    // drift back to the middle.
    struct {
        TIMER idle;
        TIMER shift;
    } gauge;

    struct {
        PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
        // Counts the frames of a burst of shots: -1 when idle, started
        // while the shot button is held, and stopped after 20 frames.
        TIMER fire_timer;
        // Counts the hits that burst sparks, of spark shots and of bomb
        // hitboxes.
        uint8_t hit_counter;
        PLAYER_LASER lasers[PLAYER_LASER_COUNT];
        float aim_angle; // that aimed shots fly at, turned by their angle
    } shots;

    PLAYER_OPTION options[PLAYER_OPTION_COUNT];

    // Hold the positions that the homing shots and the aimed shots go to.
    // The player update resets them to -999, -999 and target_found to
    // false, and the enemy update sets them. An x of -100 or less means no
    // target.
    VEC3 homing_target;
    VEC3 aim_target;
    bool target_found;
    // Is the enemy that the homing options chase and the enemy homing
    // shots fly at, set by the enemy update: the one highest up within
    // 64 in x that follows no leader. The pool clears it as the enemy goes.
    const struct ENEMY *homing_enemy;

    // Hold the effects that follow the player: while focused, while the
    // gauge is in a far zone, the ring of a death's bomb window, and the
    // aura of a bomb's invulnerable frames.
    struct {
        EFFECT *focus;
        EFFECT *gauge_full;
        EFFECT *last_word;
        EFFECT *bomb_aura;
    } effects;

    // The damage to an enemy that releases a time orb at the far human
    // zone: 27 for a human alone, else 40.
    int32_t damage_per_time_orb;

    // Hold the shot types of g_Session->run.character, unfocused and
    // focused, from the add of the player to its removal.
    SHOT_TYPE shot_type;
    SHOT_TYPE shot_type_focused;
} PLAYER;

// Holds what the player asks of the gameplay in the current frame.
typedef struct {
    // Opens the continue menu: the player respawns with no life left.
    bool out_of_lives;
} PLAYER_RESULT;

extern const PLAYER *const g_Player;

// Clears the player and every area, as Player_Register does first.
void Player_Reset(void);

// Adds the update element (priority 9), which runs calc, and the draw
// elements (priorities 9 and 10), and resets g_Player. calc runs
// Player_UpdateState, applies its result and runs Player_UpdateMove. Adding
// loads both shot types of g_Session->run.character, and fails when one
// does not load. It loads the sprites of the character, except on the next
// stage, which keeps them, sets up the gauge, and places the player at the
// bottom of the play area, respawning.
RESULT Player_Register(CHAIN_STATUS (*calc)(void *arg));

// Runs the first step of the player update: the areas, the bomb cooldown,
// the death and respawn, and the state timers. Returns what the player asks
// of the gameplay in this frame, to apply before Player_UpdateMove.
PLAYER_RESULT Player_UpdateState(void);

// Runs the second step of the player update: moves the player by the
// input, switches focus, runs the options, the shots and the firing,
// drifts the gauge, and outside a dialogue scores 100 a frame while the
// gauge is in a far zone.
void Player_UpdateMove(void);

// Removes the three elements and releases the shot types. Releases the
// sprites of the character, except in the scenes that keep them.
void Player_Remove(void);

// Returns the angle from pos to the player, or pi / 2 when they coincide.
float Player_GetAngleFrom(VEC3 pos);

// Tests the box of size centered on pos, an enemy bullet. Returns
// PLAYER_CONTACT_CLEARED when the center touches a hit area, and sets
// clear_item to its item, else PLAYER_CONTACT_BOX when the box touches the
// hitbox, else PLAYER_CONTACT_NONE. A touch of the hitbox kills the player
// when it is PLAYER_ALIVE, but returns PLAYER_CONTACT_BOX in every state.
PLAYER_CONTACT Player_CheckHit(VEC3 pos, VEC3 size);

// Returns PLAYER_CONTACT_CLEARED when pos touches a hit area, which counts
// the hit and sets clear_item to its item, else PLAYER_CONTACT_NONE. size
// is unused.
PLAYER_CONTACT Player_CheckHitAreas(VEC3 pos, VEC3 size);

// Is Player_CheckHit without the hit areas, for the bodies of enemies.
PLAYER_CONTACT Player_CheckHitIgnoringAreas(VEC3 pos, VEC3 size);

// Is like Player_CheckHit, with the box grown by 20 on each side, and
// grazes instead of killing. A touch of the graze box returns
// PLAYER_CONTACT_NONE while the player is dying or respawning.
PLAYER_CONTACT Player_CheckGraze(VEC3 pos, VEC3 size);

// Tests a laser: the box of size centered on pos, turned by angle around
// origin. A touch of the hitbox kills the player when it is PLAYER_ALIVE.
// Otherwise, with can_graze, a box within 48 pixels of the hitbox grazes
// it, except while the player is dying or respawning.
void Player_CheckLaserHit(
    VEC3 pos, VEC3 size, VEC3 origin, float angle, bool can_graze);

// Returns whether the box of size centered on pos touches the collect box
// while the player is alive or invulnerable.
bool Player_TouchesCollectBox(VEC3 pos, VEC3 size);

// Start a hit area: a width by height box at pos, or a circle of radius
// growing by growth, for frames_left frames, leaving item. Each takes the
// first free area of the first 0xbf, or the last.
PLAYER_AREA *Player_AddHitArea(
    VEC3 pos, float width, float height, int32_t item, int32_t frames_left);
PLAYER_AREA *Player_AddHitAreaCircle(
    VEC3 pos, float radius, float growth, int32_t frames_left, int32_t item);

// Start a bomb hitbox as the hit areas start, dealing damage.
PLAYER_AREA *Player_AddBombHitbox(
    VEC3 pos, float width, float height, int32_t damage, int32_t frames_left);
PLAYER_AREA *Player_AddBombHitboxCircle(
    VEC3 pos, float radius, float growth, int32_t damage, int32_t frames_left);

// Returns whether the youkai of the team is in front.
bool Player_IsYoukai(void);

// Returns the option at index, which Alice's and Remilia's bombs move and
// restart themselves.
PLAYER_OPTION *Player_GetBombOption(int32_t index);

// Aims the homing shots at pos.
void Player_SetHomingTarget(VEC3 pos);

// Aims the aimed shots at pos.
void Player_SetAimTarget(VEC3 pos);

// Marks that a boss gave the targets this frame, which keeps the lower
// enemies from taking them.
void Player_MarkTargetFound(void);

// Sets or clears the enemy of homing_enemy.
void Player_SetHomingEnemy(const struct ENEMY *enemy);

// Returns Player_CalcShotDamage for the player.
int32_t Player_CalcDamage(
    VEC3 pos, VEC3 size, int32_t *damage_taken, bool *hit_by_bomb);

// Makes a PLAYER_ALIVE player PLAYER_INVULNERABLE for frames.
void Player_MakeInvulnerable(int32_t frames);

// Keeps the player from bombing for frames.
void Player_SetBombCooldown(int32_t frames);

// Restarts the drift of the gauge as if the player had not fired for 30
// frames.
void Player_HoldGaugeDrift(void);
