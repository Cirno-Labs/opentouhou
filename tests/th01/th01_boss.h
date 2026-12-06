#pragma once

// Builds the files that the boss strategies load, and runs one boss through
// its strategy as gameplay does, with the Orb sweeping the playfield.

#include "th01/assets/loaders/sprites.h"
#include "th01/bosses/strategy.h"
#include "th01/display/draw.h"

#include "core/base/arena.h"
#include "core/vfs/types.h"

typedef struct {
    ARENA arena;
    char *directory;
    VFS *vfs;
    const BOSS_STRATEGY *strategy;
    const void *assets;
    PTN miko;
    PTN stage;
    GRF mask;
    DRAW_TEXT_FONT font;
    uint64_t tick;
    int32_t spot;
} TH01_TEST_BOSS;

// Writes a BOS file of count sprites, each width by height, that cover no
// pixel.
void Th01TestBoss_WriteBos(
    const char *directory, const char *name, int32_t width, int32_t height,
    int32_t count);

// Writes every file that the boss strategies load, except the built-in
// sprite sheets, into directory. The sprites cover no pixel.
void Th01TestBoss_WriteFiles(const char *directory);

// Returns a VFS over directory, above the built-in sprite sheets in
// TEST_SPRITE_DIR. Vfs_Destroy releases it.
VFS *Th01TestBoss_Mount(const char *directory);

// Loads the assets of strategy from vfs, and stops the test on failure.
const void *Th01TestBoss_Load(
    const BOSS_STRATEGY *strategy, VFS *vfs, const ALLOCATOR *allocator);

// Checks that boss loads from the files of Th01TestBoss_WriteFiles and
// fails to load without the file named missing.
void Th01TestBoss_CheckLoad(BOSS boss, const char *missing);

// Resets the world, loads the files of boss from a new test directory and
// sets up the fight on difficulty, with an invincible player and three
// lives. The fight runs no frame yet.
void Th01TestBoss_Begin(TH01_TEST_BOSS *fight, BOSS boss, int32_t difficulty);

// Runs the setup and entrance frames, as gameplay does before the first
// life, and returns how many frames they took.
int32_t Th01TestBoss_Enter(TH01_TEST_BOSS *fight);

// Runs one battle frame and returns what the update returns. With sweep,
// the Orb stands on the next spot of a grid over the playfield first, else
// at the top left.
bool Th01TestBoss_Step(TH01_TEST_BOSS *fight, bool sweep);

// Runs battle frames with the Orb sweeping until done returns true, at most
// frames of them, and returns how many ran.
int32_t Th01TestBoss_FightUntil(
    TH01_TEST_BOSS *fight, int32_t frames, bool (*done)(void));

// Releases what Th01TestBoss_Begin made.
void Th01TestBoss_End(TH01_TEST_BOSS *fight);
