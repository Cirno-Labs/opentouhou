#pragma once

// Lets a game ask shell/game from a tick to save the settings, which
// shell/game does after the tick.

// Asks to save current game settings, shell settings and input bindings to
// config.ini after the tick. Merges edits made on disk while the game ran.
// Multiple requests in one tick save once. Reports errors through the log.
void Shell_RequestSaveSettings(void);
