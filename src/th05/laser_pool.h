#pragma once

#include "pc98/zun/math16.h"

// Runs MAIN's 32 lasers: shoot-out lasers that grow out of their origin
// and then fly along their angle, and fixed lasers in script-chosen slots
// that wait, grow, hurt, shrink and repeat on their own timers or when
// told. They hit the player through 12 by 12 boxes every 16 pixels.

#define LASER_COUNT 32

// A laser's stage; shrinking ones go on waiting when told to rewind.
typedef enum {
    LASER_FREE,
    LASER_SHOOT_OUT,
    LASER_WAIT_TO_GROW,
    LASER_GROW,
    LASER_ACTIVE,
    LASER_SHRINK,
    LASER_SHRINK_AND_WAIT,
    LASER_DECAY,
} LASER_STATE;

// What scripts set before adding a laser. Width is in pixels, ages in
// frames: a shoot-out laser starts moving out at active_age, a fixed one
// grows at active_age and shrinks at shrink_age; ages of zero or less
// never come.
typedef struct {
    MATH16_VECTOR origin;
    uint8_t color;
    uint8_t angle;
    uint8_t width;
    uint8_t speed;
    int16_t active_age;
    int16_t shrink_age;
} LASER_TEMPLATE;

// A laser's ray runs along angle from start to end, distances from
// origin in Q12.4; width is in pixels and wraps as a signed byte while
// shrinking.
typedef struct {
    uint8_t state;
    uint8_t color;
    MATH16_VECTOR origin;
    int16_t start;
    int16_t end;
    uint8_t angle;
    uint8_t width;
    int16_t speed;
    int16_t age;
    int16_t active_age;
    int16_t shrink_age;
    uint8_t grow_width;
} LASER;

// The template and the slots.
typedef struct {
    LASER_TEMPLATE template;
    LASER slots[LASER_COUNT];
} LASER_POOL;

// The pool's state, which boss scripts read between Begin and End.
extern const LASER_POOL *const g_LaserPool;

// Starts MAIN's lasers with every slot free.
void LaserPool_Begin(void);

// Stops the pool and clears everything.
void LaserPool_End(void);

// Frees every slot, retaining the template.
void LaserPool_ResetStage(void);

// Replaces the template.
void LaserPool_SetTemplate(const LASER_TEMPLATE *value);

// Starts a 6-pixel shoot-out laser in the first free slot, 8 pixels out
// along the template's angle, at the speed tuned for performance. Queues
// effect 5. Drops the request when all slots are in use.
void LaserPool_Add(void);

// Starts a 1-pixel fixed laser in slot that grows to the template's
// width on its timers. Queues effect 5. Does nothing if slot is in use.
void LaserPool_AddFixed(uint8_t slot);

// As AddFixed, but the laser grows only through Grow and shrinks only
// through Stop.
void LaserPool_AddManual(uint8_t slot);

// Starts growing a fixed laser that waits, queuing effect 6.
void LaserPool_Grow(uint8_t slot);

// Shrinks an active fixed laser and decays a shoot-out one. Leaves
// shrinking and decaying lasers alone and frees all others.
void LaserPool_Stop(uint8_t slot);

// Moves a laser's origin, as bosses do to carry lasers along.
void LaserPool_SetOrigin(uint8_t slot, MATH16_VECTOR origin);

// Turns a laser, as bosses do to sweep lasers.
void LaserPool_SetAngle(uint8_t slot, uint8_t angle);

// Shrinks a laser and then lets it wait to grow again from age zero.
void LaserPool_Rewind(uint8_t slot);

// Moves, grows and shrinks the lasers after the player and shots. While
// clearing, shoot-out lasers decay at half speed. Queues effect 6 when a
// fixed laser starts growing. Returns whether a shoot-out or active fixed
// laser touches the player, without checking invincibility.
bool LaserPool_Update(MATH16_VECTOR player, bool clearing);

// Draws after the boss's custom bullets, in the GRCG's replacing mode:
// a colored ray with a white core and a disc at the origin while the ray
// starts there, or a decaying laser's two edges. Frees lasers whose ray
// misses the playfield.
void LaserPool_Draw(void);
