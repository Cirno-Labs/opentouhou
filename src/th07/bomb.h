#pragma once

#include "th07/anm.h"
#include "th07/effect.h"
#include "th07/item.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the twelve bombs, one per shot type unfocused and focused. Each
// bomb moves its parts, sets the damage boxes and clear areas that act
// this frame, keeps the player invulnerable and ends after its duration.
// Parts move and timers run at GameTime_GetSpeed. The clear areas also hold
// those of a Border break.

#define BOMB_PART_COUNT 0x80
#define BOMB_SPRITE_COUNT 8 // per part
#define BOMB_TRAIL_COUNT 0x20
#define BOMB_DAMAGE_BOX_COUNT 0x60
#define BOMB_CLEAR_AREA_COUNT 0x60

// Holds one of the parts that a bomb moves.
typedef struct {
    int32_t state;
    int32_t burst_timer;
    union {
        float homing_speed;
        float laser_angle;
        float speed_step; // added to speed every frame
    };
    float speed;
    float angle;
    VEC3 pos;
    VEC3 trail[BOMB_TRAIL_COUNT]; // newest first
    VEC3 velocity;
    VEC3 acceleration;
    ANM_VM vms[BOMB_SPRITE_COUNT];
    EFFECT *effect;
    TIMER timer;
} BOMB_PART;

// Holds a box of the bomb that damages enemies. The box is unused while
// size.x is 0 or less.
typedef struct {
    VEC3 pos;
    VEC3 size;
    int32_t damage; // dealt to each enemy that the box touches, per frame
    int32_t damage_dealt;
} BOMB_DAMAGE_BOX;

// Holds an area, centered on x and y, that clears the enemy bullets that
// touch it: a box while width is set, else a circle while radius is set.
// The area is freed at the start of the update after frames_left runs out.
typedef struct {
    float x;
    float y;
    float width;
    float height;
    float radius;
    float radius_growth;
    int32_t frames_left;
    ITEM_TYPE item; // what a cleared bullet turns into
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
    // Makes star items score a flat 100 instead of the graze value.
    bool flat_star_score;
} BOMB_RESULT;

typedef struct {
    bool running;
    bool focused; // when the bomb started
    int32_t duration;
    int32_t drain; // of the cherry, each frame
    TIMER timer;
    BOMB_PART parts[BOMB_PART_COUNT];
    VEC3 start_pos;
    // Bomb_ClearAreas clears the boxes at the start of each player update,
    // and the bomb sets those that act in that frame.
    BOMB_DAMAGE_BOX damage_boxes[BOMB_DAMAGE_BOX_COUNT];
    BOMB_CLEAR_AREA clear_areas[BOMB_CLEAR_AREA_COUNT];
} BOMB;

extern const BOMB *const g_Bomb;

// Stops the bomb and clears all its state.
void Bomb_Reset(void);

// Starts the bomb of g_Session->run.shot_index, the focused one with
// focused, and runs its first frame, as Bomb_Update does.
BOMB_RESULT Bomb_Start(bool focused, VEC3 player_pos, VEC3 target);

// Takes the cherry drain on a frame that the bomb timer ticks, then runs
// the bomb for a frame, with the player at player_pos and the homing
// target at target, whose x is -100 or less when there is none. On its
// first frame, the bomb shows its name with Gui_ShowBombName, collects
// every item, and sets its duration and its cherry drain. When the
// duration is over, it ends the name and stops. Returns what the bomb asks
// of the player in this frame.
BOMB_RESULT Bomb_Update(VEC3 player_pos, VEC3 target);

// Clears the sizes of the damage boxes, frees the clear areas whose
// frames ran out, and grows the circles of the others.
void Bomb_ClearAreas(void);

// Returns the damage that the damage boxes deal this frame to the enemy
// box from min to max, and adds it to the damage_dealt of each box. Sets
// *hits to the number of boxes that touch it.
int32_t Bomb_DamageEnemy(VEC3 min, VEC3 max, int32_t *hits);

// Sets the first free clear area, else the last, to a width by height box
// at pos that lasts until the next update.
void Bomb_AddClearArea(VEC3 pos, float width, float height, ITEM_TYPE item);

// Is like Bomb_AddClearArea for a circle of radius that grows by growth
// each frame for frames frames.
void Bomb_AddClearCircle(
    VEC3 pos, float radius, float growth, int32_t frames, ITEM_TYPE item);

// Tints the stage over the first and last 60 frames of the running bomb,
// then places its sprites in the play area, with the player at player_pos,
// and draws them with draw.
void Bomb_Draw(const ANM_DRAW *draw, VEC3 player_pos);
