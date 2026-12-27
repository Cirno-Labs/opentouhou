#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemy lasers: line lasers, which grow to their length and then
// fly, and beams, which grow wide, hold and narrow while they turn. Both
// hit Aya and are cut by her and by the frame of a photo.

#define LASER_COUNT 256

typedef enum {
    LASER_LINE = 0,
    LASER_BEAM = 1,
} LASER_KIND;

// The states of a laser.
typedef enum {
    LASER_REMOVED = 1, // freed at the next update
    LASER_ON = 2,
    LASER_WAITING = 3, // a beam's, 2 wide and harmless
    LASER_GROWING = 4,
    LASER_SHRINKING = 5,
} LASER_STATE;

// Moves pos to where a following beam starts this frame, or leaves it.
typedef void (*LASER_FOLLOW_FN)(VEC3 *pos);

// Holds what a laser is spawned with.
typedef struct {
    LASER_KIND kind;
    VEC3 pos;
    VEC3 velocity; // a beam's; a line laser's follows angle and speed
    float angle;
    float turn_speed; // a beam's, added to the angle each frame
    float max_length;
    float length;
    // Where a line laser's far end stops, from where it started; 0 for
    // nowhere.
    float distance;
    float width; // a beam's when it is on
    float speed; // how fast the laser grows, and a line laser flies
    int32_t wait_frames; // a beam's
    int32_t grow_frames;
    int32_t hold_frames;
    int32_t shrink_frames;
    int16_t type; // the bullet type of the sprite
    int16_t color;
    LASER_FOLLOW_FN follow; // a beam's, each frame; nullptr for none
} LASER_SPAWN;

// Holds a laser. A hit on Aya cuts the laser in a 32 by 32 box at her.
typedef struct LASER {
    struct LASER *next; // in spawn order
    struct LASER *prev;
    LASER_STATE state;
    int32_t id; // above 0
    FRAME_TIMER timer; // counts its frames; a beam's restarts each state
    VEC3 pos;
    VEC3 velocity; // a line laser's
    float angle;
    float length;
    float width;
    float speed;
    // How far a line laser has flown, which hides the flare at its start
    // once above 0.
    float traveled;
    // Counts the updates since a cut covered it; it is freed at 2.
    uint8_t cancelled;
    // What it was spawned with; a cut shortens its max_length, and the
    // pieces of a line laser's cut take the rest.
    LASER_SPAWN spawn;
    ANM_VM sprite;
    ANM_VM flare; // the glow at its start
} LASER;

typedef struct {
    LASER *first;
    LASER *last;
    int32_t count;
    int32_t last_id;
    // The rectangle that LaserPool_ClearRect cuts.
    VEC3 clear_center;
    VEC3 clear_size;
} LASER_POOL;

extern const LASER_POOL *const g_LaserPool;

// Adds the update element (calc priority 13) and the draw element (draw
// priority 13), with no lasers. The lasers draw from bullet.anm, which the
// player loads into PLAYER_EFFECT_ANM_SLOT.
RESULT LaserPool_Register(void);

// Removes both elements and frees the lasers.
void LaserPool_Remove(void);

// Spawns a laser at the end of the list. Returns its id, or 0 with
// LASER_COUNT lasers already there.
int32_t LaserPool_Spawn(const LASER_SPAWN *spawn);

// Restarts the sprite of laser id at script of the ANM file in slot and
// hides its flare, which runs on. Does nothing without a laser of that
// id.
void LaserPool_SetSprite(int32_t id, int32_t slot, int32_t script);

// Cancels every laser that is not removed into bursts along it, one each
// 12 pixels, and removes it.
void LaserPool_CancelAll(void);

// Sets the rectangle of LaserPool_ClearRect, the frame of a photo.
void LaserPool_SetClearRect(VEC3 center, VEC3 size);

// Returns how many 12-pixel pieces of the lasers that are not removed
// have their middles in the rectangle of size around center.
int32_t LaserPool_CountInRect(VEC3 center, VEC3 size);

// Returns 2 for each laser that is not removed and comes within radius of
// pos, by its length and width.
int32_t LaserPool_CountNear(VEC3 pos, float radius);

// Cuts the lasers where the rectangle covers them, in pieces of 12; each
// cut piece lays a burst and a charge item. The uncut pieces fly on as
// line lasers. Returns how many pieces were cut.
int32_t LaserPool_ClearRect(void);
