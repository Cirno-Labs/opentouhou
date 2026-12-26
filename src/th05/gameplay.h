#pragma once

#include "th05/assets/loaders/gameplay.h"
#include "th05/input.h"
#include "th05/session.h"

#include "pc98/zun/bfnt.h"

// Holds the counters of the MAIN run that runs; zero outside it.
typedef struct {
    uint32_t total_frames;
    uint32_t slow_frames;
    uint16_t std_frames;
    uint16_t frame;
    uint8_t rank;
    uint8_t slowdown;
    bool scroll_active;
    bool begun;
    bool actors_started;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Binds fresh MAIN owners and starts resumable stage setup; eye fades and
// counted waits run through Update. Borrows assets until End. Requires
// the session's fresh Stage 1 or Extra run, the program clock, the
// application audio driver, HighScores, Video and text services.
RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *assets);

// Drains ready work through the next original wait or scene request. The
// boss trigger starts Stage 1's fight without its dialogue, and ends the
// run as a quit on stages whose fight is not connected yet.
RESULT Gameplay_Update(const INPUT_SAMPLE *sample);

// Resumes after Pause.
void Gameplay_ResumePause(bool quit);

// Resumes an accepted Continue with the rest of the suspended frame,
// after Game Over has reset the resources, score, power and HUD.
void Gameplay_ResumeGameOver(void);

// Copies the current run's statistics before MAIN ends.
void Gameplay_GetStatistics(RUN_STATISTICS *out);

// Resumes after the dialogue: before the boss, the fight starts; after
// it, the departure goes on; after Stage 4's survivor's, her song title
// shows.
void Gameplay_ResumeDialogue(void);

// Drops the patterns from the stage's first on, as a dialogue's clear
// does.
RESULT Gameplay_ClearStagePatterns(void);

// Registers the stage's boss bank, 0 for STnn.BB1, after the registered
// patterns, as a dialogue's bank load does.
RESULT Gameplay_AppendBossPatterns(uint8_t bank);

// Returns Stage 4's survivor once the pair hands over, whose script the
// dialogue runs from then on.
BOSS_SURVIVOR Gameplay_GetSurvivor(void);

// Borrows the stable read-only 256-slot MAIN pattern table until End.
const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void);

// Drops all actor and source borrows and ends the owned MAIN Audio,
// HighScores and Score state without ending the resident audio driver.
void Gameplay_End(void);
