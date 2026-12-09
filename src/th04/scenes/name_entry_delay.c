#include "th04/scenes/name_entry_delay.h"

#include "th04/wait.h"

static WAIT m_Wait;

static RESULT M_Begin(const SCENE from)
{
    Wait_Delay(&m_Wait, 100);
    return OK;
}

static void M_Update(void)
{
    if (Wait_Ready(&m_Wait)) {
        Scene_Notify(SCENE_EVENT_OPEN_NAME_ENTRY);
    }
}

const SCENE_STRATEGY g_SceneNameEntryDelay = {
    .begin = M_Begin,
    .update = M_Update,
};
