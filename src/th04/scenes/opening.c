#include "th04/scenes/opening.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/fade.h"
#include "th04/display/text.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/scenes/ending.h"
#include "th04/scenes/logo.h"
#include "th04/scenes/main_menu.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/setup.h"
#include "th04/scenes/title.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    OPENING_SETUP,
    OPENING_LOGO,
    OPENING_TITLE,
    OPENING_MENU,
    OPENING_WAIT,
    OPENING_FOREIGN,
    OPENING_DEMO_FADE,
    OPENING_DEMO_HANDOFF,
    OPENING_EXIT,
    OPENING_FAILED,
} OPENING_PHASE;

static struct {
    const OPENING_ASSETS *assets;
    WAIT wait;
    FADE demo_fade;
    OPENING_PHASE phase;
    SCENE foreign; // the scene the menu opened over the opening
    int16_t idle;
    bool audio_started;
    bool quit;
} m_Opening;

static void M_Title(void)
{
    m_Opening.phase = OPENING_TITLE;
    Title_Begin(&m_Opening.assets->title, g_Session->demo != 0);
}

static RESULT M_StartSound(void)
{
    MUST(Audio_BeginProcess(PROGRAM_OPENING, &g_Session->options));
    m_Opening.audio_started = true;
    if (!g_Session->logo_shown) {
        m_Opening.phase = OPENING_LOGO;
        MUST(Logo_Begin(&m_Opening.assets->logo));
    } else {
        M_Title();
    }
    return OK;
}

static void M_ActivateBank(const BFNT *const bank)
{
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
}

static RESULT M_Menu(void)
{
    MAIN_MENU_EVENTS events;
    const RESULT result = MainMenu_Update(g_Input->actions, &events);
    Settings_Set(&g_Session->options);
    MUST(result);
    if (events.action != MAIN_MENU_NONE) {
        m_Opening.phase = OPENING_FOREIGN;
        switch (events.action) {
        case MAIN_MENU_GAME:
        case MAIN_MENU_EXTRA:
            Session_PrepareSelection(events.action == MAIN_MENU_EXTRA);
            m_Opening.foreign = SCENE_SELECT;
            Scene_Notify(SCENE_EVENT_OPEN_SELECT);
            break;
        case MAIN_MENU_SCORES:
            m_Opening.foreign = SCENE_HIGH_SCORES;
            Scene_Notify(SCENE_EVENT_OPEN_HIGH_SCORES);
            break;
        case MAIN_MENU_MUSIC:
            m_Opening.foreign = SCENE_MUSIC_ROOM;
            Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
            break;
        case MAIN_MENU_NONE:
            break;
        }
        // A scene that closes at once leaves the opening on top again.
        if (!Scene_IsOpen(m_Opening.foreign)) {
            MainMenu_Return(g_Input->actions);
            return M_Menu();
        }
        return OK;
    }
    if (events.main_iteration && m_Opening.idle >= 640) {
        Session_PrepareDemo();
        Fade_Begin(&m_Opening.demo_fade, PALETTE_FADE_TO_BLACK, 1);
        m_Opening.phase = OPENING_DEMO_FADE;
        return OK;
    }
    m_Opening.idle =
        g_Input->actions == 0 ? Math16_Wrap((int32_t)m_Opening.idle + 1) : 0;
    Session_AdvanceMenuSeed();
    m_Opening.quit = events.quit;
    Wait_Delay(&m_Opening.wait, 1);
    m_Opening.phase = OPENING_WAIT;
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        switch (m_Opening.phase) {
        case OPENING_SETUP: {
            const SETUP_EVENTS setup = Setup_Update(sample);
            SETTINGS settings = g_Session->options;
            if (setup.bgm_committed) {
                settings.bgm = setup.bgm;
            }
            if (setup.sound_effects_committed) {
                settings.sound_effects = setup.sound_effects;
            }
            if (setup.complete) {
                settings.rank = 1;
                settings.setup_complete = true;
            }
            Session_ApplyOptions(&settings);
            Settings_Set(&settings);
            if (!setup.complete) {
                return OK;
            }
            Setup_End();
            MUST(M_StartSound());
            break;
        }
        case OPENING_LOGO:
            if (!Logo_Update(sample)) {
                return OK;
            }
            Logo_End();
            Session_MarkLogoShown();
            M_Title();
            break;
        case OPENING_TITLE: {
            bool complete;
            MUST(Title_Update(&complete));
            if (!complete) {
                return OK;
            }
            Title_End();
            HighScores_ReadClearData();
            M_ActivateBank(&m_Opening.assets->score_numerals);
            M_ActivateBank(&m_Opening.assets->score_labels);
            MainMenu_Begin(
                &m_Opening.assets->menu, &m_Opening.assets->title.background,
                g_HighScores->extra_unlocked != 0);
            m_Opening.phase = OPENING_MENU;
            break;
        }
        case OPENING_MENU:
            Input_KeepSample(sample);
            return M_Menu();
        case OPENING_WAIT:
            if (!Wait_Ready(&m_Opening.wait)) {
                return OK;
            }
            if (m_Opening.quit) {
                m_Opening.phase = OPENING_EXIT;
            } else {
                m_Opening.phase = OPENING_MENU;
            }
            break;
        case OPENING_FOREIGN:
            if (Scene_IsOpen(m_Opening.foreign)) {
                return OK;
            }
            MainMenu_Return(g_Input->actions);
            return M_Menu();
        case OPENING_DEMO_FADE:
            if (Fade_Update(&m_Opening.demo_fade)) {
                m_Opening.phase = OPENING_DEMO_HANDOFF;
                Scene_Notify(SCENE_EVENT_START);
            }
            return OK;
        case OPENING_DEMO_HANDOFF:
            return OK;
        case OPENING_EXIT:
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return OK;
        case OPENING_FAILED:
            ASSERT(false);
        }
    }
}

// Starts OP's score process and text binding. Starts sound after setup.
// Borrows assets until End.
// Requires initialized application audio, scores, video and text RAM.
static RESULT M_Begin(const OPENING_ASSETS *const assets)
{
    const SESSION *const session = g_Session;
    ASSERT(m_Opening.assets == nullptr && session->program == PROGRAM_OPENING);
    ASSERT(
        session->options.setup_complete
        || assets->setup.picture.pixels != nullptr);
    ASSERT(session->logo_shown || assets->logo.picture.pixels != nullptr);
    memset(&m_Opening, 0, sizeof(m_Opening));
    m_Opening.assets = assets;
    HighScores_BeginProcess(PROGRAM_OPENING);
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font, assets->gaiji);
    if (!session->options.setup_complete) {
        Setup_Begin(&assets->setup);
        m_Opening.phase = OPENING_SETUP;
    } else {
        const RESULT result = M_StartSound();
        if (!IS_OK(result)) {
            m_Opening.phase = OPENING_FAILED;
            return result;
        }
    }
    return OK;
}

// Drains ready work at the last serviced sound/VSync time. Samples only at
// original input requests. Holds while a scene is pushed over it, and
// resumes the menu on the shared latch that scene left, without another
// reset or sample.
// Replaces OP with a demo without a suffix; quits after its last wait.
// Requires End after failure. Loads no assets; score recreation may write
// the user score file through HighScores.
static RESULT M_Step(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Opening.assets != nullptr);
    FAIL_IF(
        m_Opening.phase == OPENING_FAILED,
        "Opening requires End after failure");
    const RESULT result = M_Update(sample);
    if (!IS_OK(result)) {
        m_Opening.phase = OPENING_FAILED;
    }
    return result;
}

// Ends owned processes and text bindings before the parent releases assets.
// Leaves session program changes to the parent.
static void M_End(void)
{
    if (m_Opening.assets != nullptr) {
        Text_SetFont(nullptr, nullptr);
        Setup_End();
        Logo_End();
        Title_End();
        MainMenu_End();
        if (m_Opening.audio_started) {
            Audio_EndProcess();
        }
        HighScores_EndProcess();
        memset(&m_Opening, 0, sizeof(m_Opening));
    }
}

static void M_SceneUpdate(void)
{
    if (!Result_Log(M_Step(g_InputSample), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    Input_Clear();
    if (from != SCENE_NONE) {
        Ending_ReturnToOpening(from);
    }
    MUST(M_Begin(&g_Assets->opening));
    MusicRoom_BeginProcess();
    if (from != SCENE_NONE) {
        M_SceneUpdate();
    }
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    MusicRoom_EndProcess();
    if (next == SCENE_GAMEPLAY && !g_Session->demo_prepared) {
        Audio_FadeSong(10);
    }
    M_End();
    Wait_EndProgram();
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
