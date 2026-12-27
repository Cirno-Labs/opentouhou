#pragma once

#include <stdint.h>

// Holds the scene that the run plays, read through g_Session.

typedef struct {
    // The picked level and its scene, both from 0, as the select names
    // them.
    int32_t level;
    int32_t scene;
    // The number of the worldNN.std background that the scene plays in.
    int32_t world;
} SESSION;

extern const SESSION *const g_Session;

// Clears the run to the first scene of the first level, both 0, in world
// 1; once as the program starts.
void Session_Reset(void);

// Picks the scene that the next run plays.
void Session_SetScene(int32_t level, int32_t scene);
