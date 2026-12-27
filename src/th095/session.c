#include "th095/session.h"

#include "th095/saves.h"

#include "core/base/utils.h"

#include <string.h>

// The worlds of the scenes of Extra and the last level, by scene.
static const int8_t m_ExtraWorlds[] = { 5, 5, 6, 6, 9, 9, 10, 10 };

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

static int32_t M_World(const int32_t level, const int32_t scene)
{
    if (level < SCORE_LEVEL_EXTRA) {
        return level + 1;
    }
    const int32_t count = (int32_t)ARRAY_SIZE(m_ExtraWorlds);
    return m_ExtraWorlds[scene < count ? scene : count - 1];
}

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.world = 1;
}

void Session_SetScene(const int32_t level, const int32_t scene)
{
    m_Session.level = level;
    m_Session.scene = scene;
    m_Session.world = M_World(level, scene);
}
