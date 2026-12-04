#include "th02/scenes/scores.h"

#include "th02/display/palette.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/title.h"
#include "th02/score.h"
#include "th02/screens/scores.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include <string.h>

// Holds the browse's frame wait.
static WAIT m_Wait;

// Holds whether the entry follows the ending, which returns to the title.
static bool m_Ending;

static void M_Update(void)
{
    const SCORES_ENTRY_EVENTS events = Scores_UpdateEntry(g_Input);
    if (events.save_section) {
        g_Program.run.save_scores = true;
    }
    if (events.result == SCORES_ENTRY_COMPLETE) {
        Scene_Request(m_Ending ? SCENE_TITLE : SCENE_GAMEPLAY);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const SESSION *const session = &g_Program.run.session;
    m_Ending = from == SCENE_ENDING;
    if (!m_Ending) {
        Score_Set(session->score);
    }
    Palette_SetTone(50);
    const uint32_t date = g_Input->date != 0 ? g_Input->date : 19000101;
    const SCORES_RUN run = {
        .score = session->score,
        .stage = m_Ending ? STAGE_ENDING : (uint8_t)(session->stage + 1),
        .shot_type = session->shot_type,
        .year = (int16_t)(date / 10000),
        .day = (uint8_t)(date % 100),
        .month = (uint8_t)(date / 100 % 100),
    };
    Scores_BeginEntry(
        &g_Program.run.scores.sections[session->rank], &run, m_Ending, g_Input);
    M_Update();
    return OK;
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_Begin,
    .update = M_Update,
};

static void M_BrowseStep(void)
{
    const SCORES_VIEW_EVENTS events = Scores_UpdateView(Input_Sense(g_Input));
    if (events.done) {
        Scene_Request(SCENE_TITLE);
    } else {
        Wait_Delay(&m_Wait, events.wait_frames);
    }
}

static RESULT M_BrowseBegin(const SCENE from)
{
    memset(&m_Wait, 0, sizeof(m_Wait));
    const bool demo = from == SCENE_GAMEPLAY;
    if (demo) {
        Title_BeginProgram();
        Palette_SetTone(100);
    }
    Scores_BeginView(
        &g_Program.run.scores, &g_Settings, &g_Program.assets.title.scores,
        demo ? 350 : 2000);
    M_BrowseStep();
    return OK;
}

static void M_BrowseUpdate(void)
{
    if (Wait_Ready(&m_Wait, nullptr, 0)) {
        Wait_Cancel(&m_Wait);
        M_BrowseStep();
    }
}

const SCENE_STRATEGY g_SceneScoreBrowse = {
    .begin = M_BrowseBegin,
    .update = M_BrowseUpdate,
};
