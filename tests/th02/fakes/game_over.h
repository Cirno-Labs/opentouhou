#pragma once

// What Fake_Return(GameOver_Update, ...) makes the fake game over do.
typedef enum {
    FAKE_GAME_OVER_WAIT,
    FAKE_GAME_OVER_NAME,
    FAKE_GAME_OVER_RESUME,
    FAKE_GAME_OVER_EXIT,
} FAKE_GAME_OVER_RESULT;
