#pragma once

// Fires the shots of the player (player/character.h): runs the fire timer
// that the shot button starts.

typedef struct PLAYER PLAYER;

// Starts the fire timer of player from 0 unless it runs.
void Player_StartFiring(PLAYER *player);

// Runs the fire timer from the 20th frame of the stage, restarts it while
// the shot button is held outside a dialogue once it stops after 20
// frames, and stops it while dying or respawning.
void Player_UpdateFiring(PLAYER *player);
