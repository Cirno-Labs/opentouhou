#include "th01/bosses/boss.h"

#include "th01/session.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/vfs/mount.h"

static BOSS_STATE *m_Selected;
static const BOSS_STATE *m_Boss;
const BOSS_STATE *const *const g_Boss = &m_Boss;

void Boss_Init(void)
{
    Boss_Deselect();
}

int16_t Boss_ByDifficulty(
    const int16_t easy, const int16_t normal, const int16_t hard,
    const int16_t lunatic)
{
    switch (g_Session->settings.difficulty) {
    case DIFFICULTY_EASY:
        return easy;
    case DIFFICULTY_HARD:
        return hard;
    case DIFFICULTY_LUNATIC:
        return lunatic;
    default:
        return normal;
    }
}

RESULT Boss_LoadBos(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BOS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &reader));
    const RESULT result = Sprites_LoadBos(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

RESULT Boss_LoadBackground(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &reader));
    const RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

void Boss_Select(BOSS_STATE *const state)
{
    m_Selected = state;
    m_Boss = state;
}

void Boss_Deselect(void)
{
    m_Selected = nullptr;
    m_Boss = nullptr;
}

void Boss_AnnounceSetup(void)
{
    Hook_Call(BOSS_EVENT_SETUP, &m_Selected->hp);
}

const BOSS_STRATEGY *Boss_GetStrategy(const BOSS boss)
{
    static const BOSS_STRATEGY *const strategies[] = {
        [BOSS_SINGYOKU] = &g_BossSingyoku,
        [BOSS_YUUGENMAGAN] = &g_BossYuugenMagan,
        [BOSS_MIMA] = &g_BossMima,
        [BOSS_KIKURI] = &g_BossKikuri,
        [BOSS_ELIS] = &g_BossElis,
        [BOSS_SARIEL] = &g_BossSariel,
        [BOSS_KONNGARA] = &g_BossKonngara,
    };
    ASSERT(boss > BOSS_NONE && boss < BOSS_COUNT);
    return strategies[boss];
}
