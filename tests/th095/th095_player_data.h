#pragma once

#include <stddef.h>

// Writes Aya's files for tests: player.anm with its 6 scripts, bullet.anm
// with every script up to the death particle's, 0x122, each showing sprite
// 0 and holding, and player.sht with a hitbox of 4, an item box of 16 and
// speeds of 5 and 2.

// The full size of the player.sht that Th095PlayerData_Write writes.
#define TH095_PLAYER_SHT_SIZE 0x30

// Writes the three files as loose files in directory, player.sht cut to
// sht_size bytes.
void Th095PlayerData_Write(const char *directory, size_t sht_size);
