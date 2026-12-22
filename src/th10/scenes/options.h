#pragma once

#include "th10/scene.h"

// Runs the option menu and its key configuration, pushed over the title.

// Runs both screens at calc priority 6. The option menu changes the hints,
// the music volume and the sound effect volume as they are chosen, and its
// defaults put back all three. The key configuration assigns a pad button
// to shoot, bomb, focus, pause and skip; it keeps them only when it closes
// through its last row, and its defaults row takes back what changed since
// it opened, as the original's does. Leaving the option menu returns to
// the title menu.
extern const SCENE_STRATEGY g_SceneOptions;
