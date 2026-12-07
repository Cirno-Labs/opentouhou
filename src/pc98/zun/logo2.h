#pragma once

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

// ZUN's ZUNSOFT logo, as th04 and th05 open with it: fireworks bursting
// over ZUN00.PI. Spawns, ages and places the fireworks; the game draws
// the picture and the sprites, plays the sounds and fades.

#define ZUN_LOGO2_PYRO_COUNT 256

// The background and the four firework banks, whose patterns count on
// from one bank to the next.
typedef struct {
    PI_IMAGE picture;
    BFNT fireworks[4];
} ZUN_LOGO2_ASSETS;

typedef struct {
    bool alive;
    uint8_t age;
    MATH16_VECTOR origin;
    int16_t previous_distance;
    int16_t distance;
    int16_t speed;
    uint8_t angle;
    uint8_t pattern;
} ZUN_LOGO2_PYRO;

// One firework pattern to draw clipped at x, y.
typedef struct {
    const BFNT *bank;
    uint16_t pattern;
    int16_t x;
    int16_t y;
} ZUN_LOGO2_SPRITE;

typedef struct {
    ZUN_LOGO2_PYRO pyros[ZUN_LOGO2_PYRO_COUNT];
    // What the last tick drew, in drawing order.
    ZUN_LOGO2_SPRITE sprites[ZUN_LOGO2_PYRO_COUNT];
    uint16_t sprite_count;
    // How many fireworks burst in the last tick; each plays the
    // explosion sound once.
    uint16_t explosions;
} ZUN_LOGO2;

// Puts out every firework.
void ZunLogo2_Init(ZUN_LOGO2 *logo);

// Spawns the burst due at frame, drawing on the process RNG, then ages
// every firework and lists its sprite.
void ZunLogo2_Tick(
    ZUN_LOGO2 *logo, const ZUN_LOGO2_ASSETS *assets, uint16_t frame);

// Loads op/zun00.pi, which must be 640 by 400, and the four four-bit
// firework banks op/zun02, zun04, zun01 and zun03.bft, at least twenty
// patterns in all. The op/ folder is th04's archive layout. Leaves out
// empty on failure; the allocator keeps partial loads.
RESULT ZunLogo2_Load(
    VFS *files, const ALLOCATOR *allocator, ZUN_LOGO2_ASSETS *out);
