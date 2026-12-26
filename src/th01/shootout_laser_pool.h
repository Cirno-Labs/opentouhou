#pragma once

#include "th01/player.h"

#include "core/vfs.h"

#define SHOOTOUT_LASERS_COUNT 10

typedef struct {
    uint8_t masks[8][8][2];
} SHOOTOUT_LASERS_ASSETS;

// Clears all laser slots for a new gameplay session.
void ShootoutLaserPool_Init(void);

// Loads laser_s.bmp's widths and shifts; out is null on error.
RESULT ShootoutLaserPool_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, SHOOTOUT_LASERS_ASSETS **out);

// Spawns a laser of width 1..8 in free slot 0..9, in Q24.8 positions.
void ShootoutLaserPool_Spawn(
    int32_t slot, int16_t origin_left, int16_t origin_y, int16_t target_left,
    int16_t target_y, int16_t speed_times_eight, uint8_t color,
    int16_t detach_age, int16_t width);

// Updates slot 0..9 or all ten in order: extends, detaches, draws and hits.
// Invincibility or damaging=false suppresses hits; sliding does not.
void ShootoutLaserPool_Update(
    int32_t slot, const SHOOTOUT_LASERS_ASSETS *assets);
void ShootoutLaserPool_UpdateAll(const SHOOTOUT_LASERS_ASSETS *assets);

// Erases the first count (0..10) lasers from truncated 16-bit starts.
void ShootoutLaserPool_EraseAndReset(int32_t count);
