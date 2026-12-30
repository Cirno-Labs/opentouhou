#pragma once

#include "th095/frame_timer.h"

#include <stdint.h>

// Holds the scene that the run plays and the time left in it, read
// through g_Session.

// The scenes' music, in the order of front.anm's music titles.
typedef enum {
    SESSION_MUSIC_WIND_TOUR,
    SESSION_MUSIC_BLACK_EYES,
    SESSION_MUSIC_SLEEPLESS_EASTERN_NIGHT,
    SESSION_MUSIC_RETROSPECTIVE_KYOTO,
    SESSION_MUSIC_WIND_GOD_GIRL,
    SESSION_MUSIC_COUNT,
} SESSION_MUSIC;

typedef struct {
    // The picked level and its scene, both from 0, as the select names
    // them.
    int32_t level;
    int32_t scene;
    // The number of the worldNN.std background that the scene plays in.
    int32_t world;
    // The number of the enmNN.anm that the scene's enemies show.
    int32_t enemy;
    // The scene's script is eclNN_X.ecl, NN being enemy and X the letter
    // of this number from 0 for a: the scenes before it in its level with
    // the same enemy.
    int32_t ecl;
    SESSION_MUSIC music; // that the scene plays
    // The frames left until the scene's time runs out; 0 while its script
    // has set no limit.
    FRAME_TIMER time_left;
    // The frames of the limit that the script set last; 0 while it set
    // none. The HUD shows the time left while it is nonzero.
    int32_t time_limit;
    int32_t score; // the scoring photos' scores so far
    float score_multiplier; // that scales each photo's score
    // Set while a run that a menu's retry started loads: the HUD's frame
    // shows its restart in place of the music title.
    bool restarted;
    // Set while the scene's script mutes the camera's sounds, those of the
    // charge items and that of Aya's death.
    bool sounds_muted;
} SESSION;

extern const SESSION *const g_Session;

// Clears the run to the first scene of the first level, both 0, in world
// 1 with enemy 1; once as the program starts.
void Session_Reset(void);

// Starts a run of the scene, as its load begins: no time limit, a score
// of 0, a score multiplier of 1 and no sounds muted. The picked
// scene stays.
void Session_StartScene(void);

// Adds a scoring photo's score.
void Session_AddScore(int32_t score);

// Sets the multiplier of the photos' scores.
void Session_SetScoreMultiplier(float multiplier);

// Sets whether the run that loads was started again by a menu's retry.
void Session_SetRestarted(bool restarted);

// Sets whether sounds_muted mutes its sounds, as the scene's script asks.
void Session_SetSoundsMuted(bool muted);

// Picks the scene that the next run plays.
void Session_SetScene(int32_t level, int32_t scene);

// Returns the path of the scene's music, for Sound_PlayMusic.
const char *Session_GetMusicPath(void);

// Sets the frames left until the scene's time runs out, and the limit.
void Session_SetTimeLimit(int32_t frames);

// Counts one calc of the time left at the game speed while it runs, with
// a sound as each of its last 10 seconds starts, a louder one in its last
// 5. Returns whether the time ran out in this calc.
bool Session_CountDownTime(void);
