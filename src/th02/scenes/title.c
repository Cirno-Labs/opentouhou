#include "th02/scenes/title.h"

#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/hook.h"

// Holds the reference VSyncs counted by the last update, which tell
// whether this tick has one.
static uint64_t m_Edges;

// Starts the demo or the game that the menu chose, then MAIN or MAINE.
static void M_Start(const MAIN_MENU_EVENTS *const events)
{
    SESSION *const session = &g_Program.run.session;
    const bool demo = events->action == MAIN_MENU_DEMO;
    if (demo) {
        Session_BeginDemo(session, &g_Settings, events->demo);
        Session_ConfigureDemo(session);
        g_Program.run.save_settings = true;
        Opening_RecordDemo(events->demo);
    } else {
        Audio_FadeSong(15);
        Hook_Call(PROGRAM_EVENT_START, session);
    }
    Scene_Request(
        session->stage == STAGE_ENDING ? SCENE_ENDING : SCENE_GAMEPLAY);
}

static RESULT M_Begin(const SCENE from)
{
    m_Edges = g_WaitVSync->edges;
    g_Program.run.ending_program = false;
    if (from == SCENE_NONE) {
        Opening_Begin(
            &g_Program.assets.opening, &g_Program.run.session, &g_Settings,
            &g_Program.run.scores, &g_Program.display.console, 1);
        return OK;
    }
    Palette_SetTone(0);
    Text_ConsoleClear(&g_Program.display.console);
    Draw_ClipReset();
    g_Program.display.gaiji = g_Program.assets.opening.gaiji;
    if (g_Program.run.session.demo_num != 0) {
        Opening_BeginDemoReturn(Input_Sense(g_Input));
    } else {
        Opening_BeginProgram();
        Opening_Update(false, Input_Sense(g_Input), Input_HasLogoKey(g_Input));
    }
    return OK;
}

static void M_Update(void)
{
    const bool edge = g_WaitVSync->edges != m_Edges;
    m_Edges = g_WaitVSync->edges;
    const OPENING_EVENTS events =
        Opening_Update(edge, Input_Sense(g_Input), Input_HasLogoKey(g_Input));
    const MAIN_MENU_EVENTS menu = events.menu_events;
    if (events.save_settings) {
        g_Program.run.save_settings = true;
    }
    if (menu.quit) {
        Scene_Request(SCENE_NONE);
    } else if (
        menu.action == MAIN_MENU_START || menu.action == MAIN_MENU_EXTRA
        || menu.action == MAIN_MENU_DEMO) {
        M_Start(&menu);
    } else if (menu.action != MAIN_MENU_NONE) {
        g_Program.run.request = menu.action;
        Scene_Request(SCENE_NONE);
    }
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
