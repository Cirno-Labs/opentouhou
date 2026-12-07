#pragma once

// Runs the shared pool of 32 ordinary shot pairs. Movement and hit tests
// run during updates; sprite animation advances only on actual draws.

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

void ShotPool_Init(void);

// Frees pairs at round start without clearing their payloads.
void ShotPool_BeginRound(void);

// Adds one, two or four pairs at center, taking the first free slots.
// Plays no sound and adds none of Reimu Hyper's extra amulets.
void ShotPool_Add(uint8_t player, MATH16_VECTOR center, uint8_t pairs);
void ShotPool_Update(void);

// Uses each player's selected 320x16 shot picture and foreground shift.
void ShotPool_Draw(
    const PI_IMAGE *const pictures[2], const int16_t foreground_shift[2]);

// Consumes overlapping pairs in slot order, adding fixed hit circles.
// Returns two damage per pair. Does not check for defeat or a negative
// target Y.
uint8_t ShotPool_Hit(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius,
    int16_t foreground_shift);
