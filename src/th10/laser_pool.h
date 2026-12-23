#pragma once

#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemy lasers: line lasers, which grow, fly and run commands,
// and beams, which grow wide, hold and narrow. Tests them against the
// player, and cancels them into cancel sprites and items.

#define LASER_COUNT 256

typedef enum {
    LASER_LINE = 0,
    LASER_BEAM = 1,
} LASER_KIND;

// The states of a laser. A line laser flies in LASER_ON; a beam waits,
// grows, holds in LASER_ON and shrinks.
typedef enum {
    LASER_REMOVED = 1, // freed at the next update
    LASER_ON = 2,
    LASER_WAITING = 3,
    LASER_GROWING = 4,
    LASER_SHRINKING = 5,
} LASER_STATE;

// Holds what a laser is spawned with. A line laser starts length long and
// grows by speed a frame to max_length, then flies at speed along angle
// until it has flown distance, if distance is above 0. A beam grows its
// length by speed a frame to max_length and turns by turn_speed a frame;
// its width grows to width over grow_frames after wait_frames, holds for
// hold_frames and falls to 0 over shrink_frames.
typedef struct {
    LASER_KIND kind;
    VEC3 pos;
    VEC3 velocity; // a beam's; a line laser's follows angle and speed
    float angle;
    float speed;
    float length;
    float max_length;
    float distance;
    float width;
    float turn_speed;
    int32_t wait_frames;
    int32_t grow_frames;
    int32_t hold_frames;
    int32_t shrink_frames;
    int16_t type; // the bullet type of the sprite
    int16_t color;
    bool additive; // draws the beam with additive blending
    // A line laser's commands, which it changes as it runs them. It
    // starts them as a bullet does (see BULLET_FLAG), at the start of each
    // update, and runs only ACCELERATE, TURN, the bounces and WAIT, in that
    // order. ACCELERATE also turns it along its velocity, and TURN takes
    // args[0] as it is. A bounce, while `frames` is above 0, which each
    // start counts down, spawns this spawn again from the head once the
    // head leaves the play area, turned off the edge, at speed args[0] or
    // its own when that is below 0. CANCEL sets the state to
    // LASER_WAITING and SET_TURNS sets the id. The other flags that start
    // a behavior stay set and run nothing, holding back the commands that
    // are not concurrent. Its behaviors and turns play sound 24.
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT];
} LASER_SPAWN;

// Holds a laser. Each frame, a line laser over 16 long and 3 wide, and a
// beam over 16 long that grows or is on, test the player against the band
// from a tenth of their length, 0.8 of it long, and narrower than they
// are drawn. A hit cuts the laser in a 32 by 32 box at the player; a graze
// shows a spark at the player and plays the graze sound on the frames
// where timer is a multiple of 5.
typedef struct LASER {
    struct LASER *next; // in spawn order
    struct LASER *prev;
    LASER_KIND kind;
    LASER_STATE state;
    int32_t id; // above 0
    FRAME_TIMER timer; // counts its frames; a beam's restarts each state
    VEC3 pos;
    VEC3 velocity;
    float angle;
    float length;
    float width;
    // A line laser's growth and speed; a beam's length growth.
    float speed;
    // How far a line laser has flown. The flare shows while it is 0; a line
    // laser spawned with a length starts at 0.01.
    float traveled;
    float max_length;
    float distance;
    float target_width; // a beam's
    float turn_speed;
    int32_t wait_frames;
    int32_t grow_frames;
    int32_t hold_frames;
    int32_t shrink_frames;
    // Holds a line laser's play area test back while above 0, 30 frames
    // from its spawn.
    FRAME_TIMER start_timer;
    int16_t type;
    int16_t color;
    // Counts the updates since it was cancelled; it is freed at 2.
    uint8_t cancelled;
    // What a line laser was spawned with, which the pieces of a cut and
    // the bounces take, and the commands it runs.
    LASER_SPAWN spawn;
    int32_t next_command;
    uint32_t running; // the BULLET_FLAG of the behaviors that run
    BULLET_ACCELERATE accelerate;
    BULLET_TURN turn;
    float bounce_speed;
    FRAME_TIMER wait_timer;
    ANM_VM sprite;
    ANM_VM flare; // the glow at its start
} LASER;

typedef struct {
    LASER *first;
    LASER *last;
    int32_t count;
    int32_t last_id;
} LASER_POOL;

extern const LASER_POOL *const g_LaserPool;

// Loads bullet.anm into BULLET_ANM_SLOT, unless it is there, and adds the
// update (priority 19) and draw (27) elements, with no lasers.
RESULT LaserPool_Register(void);

// Removes the elements and frees the lasers.
void LaserPool_Remove(void);

// Frees every laser at once, without its cancel, as a next stage starts.
// The ids go on from the last one.
void LaserPool_Reset(void);

// Spawns a laser at the end of the list. Returns its id, or 0 with
// LASER_COUNT lasers already there.
int32_t LaserPool_Spawn(const LASER_SPAWN *spawn);

// Returns the laser of id, or nullptr for none.
LASER *LaserPool_Find(int32_t id);

// Cancels the laser of id, if there is one: lays cancel sprites every 12
// along it, a beam's only in the play area. Returns how many it laid.
int32_t LaserPool_Cancel(int32_t id);

// Cancels the laser of id as LaserPool_Cancel does, and drops an
// ITEM_CANCEL at each cancel sprite in the play area.
int32_t LaserPool_CancelToItems(int32_t id);

// Frees every laser at the next update with no cancel sprites, unless it
// is removed or cancelled already.
void LaserPool_FreeAll(void);

// Cancels every laser that is not removed, as LaserPool_Cancel does.
void LaserPool_CancelAll(void);

// Cancels every laser as LaserPool_CancelAll does, into items as
// LaserPool_CancelToItems does.
void LaserPool_CancelAllToItems(void);

// Cancels the lasers that a circle at center of radius touches, as
// LaserPool_Cancel does. Returns how many cancel sprites they laid.
int32_t LaserPool_ClearCircle(VEC3 center, float radius);

// Cancels the lasers as LaserPool_ClearCircle does, into items as
// LaserPool_CancelToItems does.
int32_t LaserPool_ClearCircleToItems(VEC3 center, float radius);

// Cuts the lasers where a rectangle at center of size covers them. Each
// laser is cut in pieces of 12 from 6 along it; each cut piece lays a
// cancel sprite. A line laser keeps its first piece left whole, at least
// 18 long, and the rest spawn as line lasers of their own; a beam keeps
// its first whole piece unless its first is cut, and the rest fly off as
// line lasers at speed 8. Returns how many pieces were cut.
int32_t LaserPool_CutRect(VEC3 center, VEC3 size);

// Cuts the lasers as LaserPool_CutRect does, and drops an ITEM_CANCEL at
// each cut piece in the play area.
int32_t LaserPool_CutRectToItems(VEC3 center, VEC3 size);

// Cuts the lasers as LaserPool_CutRect does where a circle at center of
// radius covers them.
int32_t LaserPool_CutCircle(VEC3 center, float radius);

// Cuts the lasers as LaserPool_CutCircle does, into items as
// LaserPool_CutRectToItems does.
int32_t LaserPool_CutCircleToItems(VEC3 center, float radius);
