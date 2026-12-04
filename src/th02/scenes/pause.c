#include "th02/scenes/pause.h"

#include "th02/game_manager.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/screens/pause.h"
#include "th02/wait.h"

// Runs the menu from pause_keys until it waits for a frame or closes; a
// close resumes the stage and pops the menu.
static void M_Run(uint16_t pause_keys)
{
    const uint16_t keys = Input_Sense(g_Input);
    while (true) {
        const PAUSE_EVENTS events = Pause_Update(pause_keys);
        if (events.result == PAUSE_FRAME) {
            Wait_ResetFrame();
            return;
        }
        if (events.result != PAUSE_INPUT) {
            GameManager_Resume(events.result == PAUSE_QUIT, events.keys);
            Scene_Pop();
            return;
        }
        pause_keys = keys;
    }
}

static RESULT M_Begin(SCENE)
{
    Pause_Begin(&g_Program.assets.gameplay.pause, g_Stage->world.keys);
    M_Run(0);
    return OK;
}

static void M_Update(void)
{
    if (g_WaitVSync->count1 >= 1) {
        M_Run(0);
    }
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
};
