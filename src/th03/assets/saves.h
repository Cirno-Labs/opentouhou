#pragma once

// Reads and writes YUME.NEM and imports original YUME.CFG settings once.
// User files take precedence; the original files remain read-only.

#include "th03/settings.h"

#include "core/vfs.h"

#define HIGH_SCORES_SECTIONS 4
#define HIGH_SCORES_PLACES 10
#define HIGH_SCORES_NAME_LENGTH 8

typedef struct {
    char name[HIGH_SCORES_NAME_LENGTH + 1];
    uint32_t score;
    uint8_t continues;
    uint8_t leading_digit;
    uint8_t character;
    uint8_t stage;
} HIGH_SCORE_RECORD;

typedef struct {
    HIGH_SCORE_RECORD records[HIGH_SCORES_PLACES];
    uint8_t cleared;
    uint8_t reserved;
    uint8_t keys[2];
} HIGH_SCORE_SECTION;

typedef struct {
    HIGH_SCORE_SECTION sections[HIGH_SCORES_SECTIONS];
} HIGH_SCORES;

// Loads the user file, imports the original only while config.ini is absent,
// or creates factory scores. Persists new user scores atomically. Invalid
// input and failed writes leave out and existing files unchanged.
RESULT Saves_LoadScores(VFS *original_files, VFS *user_files, HIGH_SCORES *out);

// Replaces the user file atomically. Names have eight characters from the
// original entry alphabet; character is 0..9 and stage is 0..9 or 99 (ALL).
// Retains each section's reserved byte and encryption keys.
RESULT Saves_SaveScores(VFS *user_files, const HIGH_SCORES *scores);

// Unlocks Chiyuri and Yumemi when any rank has the clear marker 99.
bool Saves_CharactersUnlocked(const HIGH_SCORES *scores);

// Prepares one rank for persistence with three master-LCG draws. A stage 99
// clear with all three credits remaining sets its persistent unlock marker.
void Saves_PrepareSection(
    HIGH_SCORE_SECTION *section, uint32_t *seed, uint8_t stage,
    uint8_t credits);

// Imports the original YUME.CFG only when config.ini is absent. An empty
// config.ini blocks import. DOS process bytes have no native meaning.
// A missing original file succeeds without changing settings.
RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
