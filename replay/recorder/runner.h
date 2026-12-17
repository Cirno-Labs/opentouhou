#pragma once

#include "replay/recorder/game.h"

// Plays a run headless by a plan (recorder/plan.h) and saves it: an input
// script, or the game's own replay. A game gives a RECORDER_GAME
// (recorder/game.h) to Recorder_Main.

// Runs the program of game: <game>record --data DIR --out PATH (--plan FILE
// | -e TEXT). FILE is a loose plan or an .othtc whose plan attachment it
// runs. Returns 0 on success, 1 on an error.
int Recorder_Main(const RECORDER_GAME *game, int argc, char **argv);
