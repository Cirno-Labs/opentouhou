#pragma once

#include "th06/anm.h"
#include "th06/session.h"
#include "th06/strings.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the bombs of the four shot types: the orbs of Reimu A, the pillars
// of Reimu B, the stars of Marisa A and the beam of Marisa B. Each bomb
// sets the boxes that damage enemies and clear bullets, keeps the player
// invulnerable, and ends after its duration. Each character's bombs sit in
// bomb/, one strategy per shot type.

#define BOMB_PART_COUNT 8
#define BOMB_SPRITE_COUNT 32
#define BOMB_DAMAGE_BOX_COUNT 32
#define BOMB_CLEAR_AREA_COUNT 16
// The x of the homing target when there is none, or less.
#define BOMB_NO_TARGET -100.0f
// The frame on which a bomb starts to shake the screen.
#define BOMB_SHAKE_FRAME 60

// Holds one of the parts that a bomb moves: the orbs of Reimu A, the
// pillars of Reimu B, the stars of Marisa A. For an orb of Reimu A, state
// is 1 while it flies; from 2 it counts the frames of its burst up to 30.
typedef struct {
    int32_t state;
    float speed;
    VEC3 pos;
    VEC3 velocity;
} BOMB_PART;

// Holds a box of the bomb that damages enemies. The box is unused while
// size.x is 0 or less.
typedef struct {
    VEC3 pos;
    VEC3 size;
    int32_t damage; // dealt to each enemy that the box touches, per frame
    int32_t damage_dealt;
} BOMB_DAMAGE_BOX;

// Holds a box of the bomb, centered on x and y, that clears the enemy
// bullets that touch it. The box is unused while width is 0.
typedef struct {
    float x;
    float y;
    float width;
    float height;
} BOMB_CLEAR_AREA;

// Holds what the bomb asks of the player in the current frame. The same
// values hold from the start of the bomb, except that invulnerable ends
// and speed_scale returns to 1 in the frame that the bomb stops.
typedef struct {
    bool invulnerable;
    // Sets the invulnerable timer of the player as the bomb starts. The
    // timer runs on after the bomb stops.
    int32_t invulnerable_frames;
    float speed_scale; // of the movement
} BOMB_RESULT;

typedef struct {
    bool running;
    int32_t duration;
    TIMER timer;
    BOMB_PART parts[BOMB_PART_COUNT];
    ANM_VM vms[BOMB_SPRITE_COUNT];
    // Bomb_ClearAreas clears the boxes at the start of each player update,
    // and the bomb sets those that act in that frame.
    BOMB_DAMAGE_BOX damage_boxes[BOMB_DAMAGE_BOX_COUNT];
    BOMB_CLEAR_AREA clear_areas[BOMB_CLEAR_AREA_COUNT];
    // The player position and homing target that the running Bomb_Start,
    // Bomb_Update or Bomb_Draw got.
    VEC3 player_pos;
    VEC3 target;
    // What the running bomb asks of the player, from its start.
    int32_t invulnerable_frames;
    float speed_scale;
} BOMB;

// One shot type's bomb: the sprite beside its name, its name, and the
// hooks that run it for a frame and draw it.
typedef struct {
    int32_t portrait;
    STRING name;
    void (*update)(BOMB *bomb);
    void (*draw)(BOMB *bomb, const ANM_DRAW *draw);
} BOMB_STRATEGY;

// Each character's bombs, by shot_type.
extern const BOMB_STRATEGY g_BombReimu[SHOT_TYPE_COUNT];
extern const BOMB_STRATEGY g_BombMarisa[SHOT_TYPE_COUNT];

extern const BOMB *const g_Bomb;

// Stops the bomb and clears all its state.
void Bomb_Reset(void);

// Starts the bomb of the shot type and runs its first frame, as
// Bomb_Update does.
BOMB_RESULT Bomb_Start(VEC3 player_pos, VEC3 target);

// Runs the bomb of the shot type for a frame while it runs, with the
// player at player_pos and the homing target at target, whose x is -100
// or less when there is none. On its first frame, the bomb shows its name
// with Gui_ShowBombName, collects every item and sets its duration. When
// the duration is over, it ends the name and stops. Returns what the bomb
// asks of the player in this frame.
BOMB_RESULT Bomb_Update(VEC3 player_pos, VEC3 target);

// Clears the sizes of the damage boxes and clear areas. A bomb that sets
// the size of a clear area without its place reuses the place of the
// frame before.
void Bomb_ClearAreas(void);

// Returns the damage that the damage boxes deal this frame to the enemy
// box from min to max, and adds it to the damage_dealt of each box. Sets
// *hits to the number of boxes that touch it.
int32_t Bomb_DamageEnemy(VEC3 min, VEC3 max, int32_t *hits);

// Records the active bomb, with the player at player_pos, and updates its
// sprite positions.
void Bomb_Draw(VEC3 player_pos);

// Shows the name of the run's bomb, for a strategy's first frame.
void Bomb_ShowName(void);

// Returns whether the bomb runs its first frame.
bool Bomb_IsStarting(const BOMB *bomb);

// Ends the bomb once its duration is over, and returns whether it did.
bool Bomb_EndIfOver(BOMB *bomb);

// Returns whether the bomb sets its boxes this frame: on the frames that
// are not a multiple of every.
bool Bomb_IsBoxFrame(const BOMB *bomb, int32_t every);

// Ticks the bomb's timer, at the end of a strategy's frame.
void Bomb_FinishFrame(BOMB *bomb);

// Moves vm to pos in the play area, at depth 0, offset by the vm's
// pos_offset with offset.
void Bomb_Place(ANM_VM *vm, VEC3 pos, bool offset);
