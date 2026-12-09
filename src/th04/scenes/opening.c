#include "th04/scenes/opening.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/scenes/music_room.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

static struct {
    bool begun;
    bool audio_started;
    bool failed;
} m_Opening;

static RESULT M_StartSound(void)
{
    MUST(Audio_BeginProcess(PROGRAM_OPENING, &g_Session->options));
    m_Opening.audio_started = true;
    if (!g_Session->logo_shown) {
        Scene_Notify(SCENE_EVENT_OPEN_LOGO);
    } else {
        Scene_Notify(SCENE_EVENT_OPEN_TITLE);
    }
    return OK;
}

// Ends MAINE's audio and saves processes when MAINE ran, then clears
// VRAM, and text unless from gameplay, resets the palette and restarts
// the clock.
static void M_Return(const SCENE from)
{
    if (g_Session->program == PROGRAM_ENDING) {
        HighScores_EndProcess();
        Audio_EndProcess();
        Session_EndEnding();
    }
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
    if (from != SCENE_GAMEPLAY) {
        Text_Clear(0);
    }
    Palette_Reset();
    Palette_Show();
    Wait_BeginProgram();
}

static RESULT M_Begin(const SCENE from)
{
    Input_Clear();
    if (from != SCENE_NONE) {
        M_Return(from);
    }
    ASSERT(!m_Opening.begun && g_Session->program == PROGRAM_OPENING);
    const OPENING_ASSETS *const assets = &g_Assets->opening;
    memset(&m_Opening, 0, sizeof(m_Opening));
    m_Opening.begun = true;
    HighScores_BeginProcess(PROGRAM_OPENING);
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font, assets->gaiji);
    if (!g_Session->options.setup_complete) {
        Scene_Notify(SCENE_EVENT_OPEN_SETUP);
    } else {
        const RESULT result = M_StartSound();
        if (!IS_OK(result)) {
            m_Opening.failed = true;
            return result;
        }
    }
    MusicRoom_BeginProcess();
    return OK;
}

static void M_Update(void)
{
    if (!m_Opening.failed && !m_Opening.audio_started) {
        m_Opening.failed = !Result_Log(M_StartSound(), LOG_LEVEL_ERROR);
    } else if (!m_Opening.failed) {
        Scene_Notify(SCENE_EVENT_OPEN_TITLE);
    }
    if (m_Opening.failed) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

static void M_End(const SCENE next)
{
    MusicRoom_EndProcess();
    if (next == SCENE_GAMEPLAY && !g_Session->demo_prepared) {
        Audio_FadeSong(10);
    }
    if (m_Opening.begun) {
        Text_SetFont(nullptr, nullptr);
        if (m_Opening.audio_started) {
            Audio_EndProcess();
        }
        HighScores_EndProcess();
        memset(&m_Opening, 0, sizeof(m_Opening));
    }
    Wait_EndProgram();
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
