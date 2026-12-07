#pragma once

#include "th07/anm.h"
#include "th07/effect_pool.h"
#include "th07/item_pool.h"
#include "th07/session.h"
#include "th07/strings.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the twelve bombs, one per shot type unfocused and focused. Each
// bomb moves its parts, sets the damage boxes and clear areas that act
// this frame, keeps the player invulnerable and ends after its duration.
// Parts move and timers run at GameTime_GetSpeed. The clear areas also hold
// those of a Border break. Each character's bombs sit in bomb/,
// one strategy per shot type and focus.

#define BOMB_PART_COUNT 0x80
#define BOMB_SPRITE_COUNT 8 // per part
#define BOMB_TRAIL_COUNT 0x20
#define BOMB_DAMAGE_BOX_COUNT 0x60
#define BOMB_CLEAR_AREA_COUNT 0x60
// The x of the homing target when there is none, or less.
#define BOMB_NO_TARGET -100.0f
// The frame on which a bomb starts to shake the screen.
#define BOMB_SHAKE_FRAME 60
// The states of a part.
#define BOMB_PART_FREE 0
#define BOMB_PART_FLYING 1
#define BOMB_PART_BURST 2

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
    // The player position and homing target that the running Bomb_Start,
    // Bomb_Update or Bomb_Draw got.
    VEC3 player_pos;
    VEC3 target;
    // What the running bomb asks of the player, from its start.
    int32_t invulnerable_frames;
    float speed_scale;
    bool flat_star_score;
} BOMB;

// One bomb of a shot type and focus: the sprite beside its name, its name,
// and the hooks that run it for a frame and draw it.
typedef struct {
    int32_t portrait;
    STRING name;
    void (*update)(BOMB *bomb);
    void (*draw)(BOMB *bomb, const ANM_DRAW *draw);
} BOMB_STRATEGY;

// Each character's bombs, by shot_type * 2 + focused.
extern const BOMB_STRATEGY g_BombReimu[SHOT_TYPE_COUNT * 2];
extern const BOMB_STRATEGY g_BombMarisa[SHOT_TYPE_COUNT * 2];
extern const BOMB_STRATEGY g_BombSakuya[SHOT_TYPE_COUNT * 2];

extern const BOMB *const g_Bomb;

// Stops the bomb and clears all its state.
void Bomb_Reset(void);

// Starts the bomb of g_Session->run.shot_index, the focused one with
// focused, and runs its first frame, as Bomb_Update does. Unlike th06's,
// the original has a focused bomb for each shot type.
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

// Sets the first free clear area, else the last, to a circle of radius at
// pos that grows by growth each frame for frames frames.
void Bomb_AddClearCircle(
    VEC3 pos, float radius, float growth, int32_t frames, ITEM_TYPE item);

// Tints the stage over the first and last 60 frames of the running bomb,
// then places its sprites in the play area, with the player at player_pos,
// and draws them with draw. Unlike th06's, the original draws the bomb in
// the player's drawing pass, so draw comes from the caller.
void Bomb_Draw(VEC3 player_pos, const ANM_DRAW *draw);

// Shows the name of the running bomb, for a strategy's first frame.
void Bomb_ShowName(void);

// Returns whether the bomb's timer ticked to frame this frame.
bool Bomb_HasTickedTo(const BOMB *bomb, int32_t frame);

// Returns whether the bomb runs its first frame.
bool Bomb_IsStarting(const BOMB *bomb);

// Ends the bomb once its duration is over, and returns whether it did.
bool Bomb_EndIfOver(BOMB *bomb);

// Ticks the bomb's timer at GameTime_GetSpeed, at the end of a strategy's
// frame.
void Bomb_FinishFrame(BOMB *bomb);

// Sets the cherry drain of each frame to share of the cherry, less on the
// harder difficulties, over the duration, in tens and at least minimum over
// the duration.
void Bomb_SetDrain(BOMB *bomb, int32_t minimum, float share);

// Sets the first free clear area, else the last, to a box of width and
// height at pos for this frame, and returns it.
BOMB_CLEAR_AREA *Bomb_AddClearArea(
    BOMB *bomb, VEC3 pos, float width, float height, ITEM_TYPE item);

// Moves vm to pos in the play area, at depth 0.
void Bomb_Place(ANM_VM *vm, VEC3 pos);

// Turns vm to angle.
void Bomb_Turn(ANM_VM *vm, float angle);
