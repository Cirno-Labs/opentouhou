#pragma once

// Reads and writes YUME.NEM and imports original YUME.CFG settings once.
// User files take precedence; the original files remain read-only.

#include "th03/settings.h"

#include "core/vfs.h"
#include "pc98/zun/random.h"

#define HIGH_SCORE_LIST_COUNT 4
#define HIGH_SCORE_LIST_SIZE 10
#define HIGH_SCORE_NAME_LENGTH 8

typedef struct {
    char name[HIGH_SCORE_NAME_LENGTH + 1];
    uint32_t score;
    uint8_t continues;
    uint8_t leading_digit;
    uint8_t character;
    uint8_t stage;
} HIGH_SCORE;

typedef struct {
    HIGH_SCORE entries[HIGH_SCORE_LIST_SIZE];
    uint8_t clear_marker;
    uint8_t reserved;
    uint8_t keys[2];
} HIGH_SCORE_LIST;

typedef struct {
    HIGH_SCORE_LIST lists[HIGH_SCORE_LIST_COUNT];
} HIGH_SCORES;

// Loads the user file, imports the original only while config.ini is absent,
// or creates the factory lists. Persists new user high scores atomically.
// Invalid input and failed writes leave out and existing files unchanged.
RESULT Saves_LoadHighScores(
    VFS *original_files, VFS *user_files, HIGH_SCORES *out);

// Replaces the user file atomically. Names have eight bytes from the
// original entry alphabet; character is 0..9 and stage is 0..9 or 99 (ALL).
// Retains each chunk's reserved byte and encryption keys.
RESULT Saves_SaveHighScores(VFS *user_files, const HIGH_SCORES *high_scores);

// Unlocks Chiyuri and Yumemi when any difficulty has the clear marker 99.
bool Saves_AreCharactersUnlocked(const HIGH_SCORES *high_scores);

// Prepares one difficulty for persistence with three master-LCG draws. A stage
// 99 clear with all three credits remaining sets its persistent unlock marker.
void Saves_PrepareList(
    HIGH_SCORE_LIST *list, RANDOM_STATE *random, uint8_t stage,
    uint8_t credits);

// Imports the original YUME.CFG only when config.ini is absent. An empty
// config.ini blocks import. DOS process bytes have no native meaning.
// A missing original file succeeds without changing settings.
RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
