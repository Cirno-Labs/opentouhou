#pragma once

// Owns the shared pool of 32 ordinary shot pairs. Movement and hit tests
// run during updates; sprite animation advances only on actual draws.

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

void Shots_Init(void);

// Frees pairs at round start without clearing their payloads.
void Shots_BeginRound(void);

// Adds one, two or four pairs at center, taking the first free slots.
// Sound and Reimu Hyper's additional amulets belong to the caller.
void Shots_Add(uint8_t player, MATH16_VECTOR center, uint8_t pairs);
void Shots_Update(void);

// Uses each player's selected 320x16 shot picture and foreground shift.
void Shots_Draw(
    const PI_IMAGE *const pictures[2], const int16_t foreground_shift[2]);

// Consumes overlapping pairs in slot order, adding fixed hit circles.
// Returns two damage per pair. Guards for defeat and negative target Y
// belong to the combat caller.
uint8_t Shots_Hit(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius,
    int16_t foreground_shift);
