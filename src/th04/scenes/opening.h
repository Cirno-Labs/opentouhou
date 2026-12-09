#pragma once

#include "th04/scene.h"

// Begins OP on a fresh input latch. After MAIN or MAINE, first ends
// MAINE's audio and saves processes when it ran, clears VRAM and the
// palette and restarts the clock. Then begins OP's score process, text
// binding and the music room's process. Opens the first-run setup, then
// starts sound and opens the logo when it has not been shown, then the
// title, each when the one before closes. Fades the song when it ends
// for a game, not a demo. Unlike th03's, setup, logo and title run as
// scenes pushed over it, since th04's OP is one process that keeps its
// audio, scores and font across them.
extern const SCENE_STRATEGY g_SceneOpening;
