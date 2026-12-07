#include "tests/th02/fakes/scenes/name_entry.h"

#include "tests/th02/fakes/fake.h"
#include "th02/high_scores.h"

FAKE_NAME_ENTRY fake_NameEntry;

static bool m_Ending;

static void M_EntryUpdate(void)
{
    Fake_Called("HighScores_UpdateEntry");
    if (!fake_NameEntry.complete) {
        return;
    }
    if (fake_NameEntry.save_section) {
        HighScores_QueueSave();
    }
    fake_NameEntry.save_section = false;
    Scene_Notify(m_Ending ? SCENE_EVENT_DONE : SCENE_EVENT_CONTINUE_PROMPT);
}

static RESULT M_EntryBegin(const SCENE from)
{
    Fake_Called("HighScores_BeginEntry");
    m_Ending = from == SCENE_ENDING;
    M_EntryUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneNameEntry = {
    .begin = M_EntryBegin,
    .update = M_EntryUpdate,
};
