#include "th05/stage.h"

#include "th05/enemy_pool.h"

#include "core/base/assert.h"

#include <string.h>

static struct {
    const STAGE_SCRIPT *script;
    uint16_t wave;
    bool active;
    bool begun;
} m_Stage;

RESULT Stage_Begin(const STAGE_SCRIPT *const script)
{
    Stage_End();
    FAIL_IF(
        script == nullptr || script->wave_count == 0
            || script->waves == nullptr,
        "Missing STD enemy schedule");
    FAIL_IF(
        script->script_count == 0 || script->script_count > 32,
        "Invalid STD enemy script count");
    for (size_t i = 0; i < script->script_count; i++) {
        FAIL_IF(
            script->scripts[i].bytes == nullptr || script->scripts[i].size == 0,
            "Missing STD enemy script");
    }
    FAIL_IF(
        script->spawn_count != 0 && script->spawns == nullptr,
        "Missing STD enemy spawn records");
    for (size_t i = 0; i < script->wave_count; i++) {
        const STAGE_WAVE *const wave = &script->waves[i];
        FAIL_IF(
            wave->frame == 0 || wave->spawn_count == 0
                || (size_t)wave->first_spawn + wave->spawn_count
                    > script->spawn_count,
            "Invalid STD wave extent");
    }
    for (size_t i = 0; i < script->spawn_count; i++) {
        const STAGE_SPAWN *const spawn = &script->spawns[i];
        FAIL_IF(
            spawn->script >= script->script_count,
            "STD spawn references missing enemy script");
        FAIL_IF(
            spawn->item > 6 && spawn->item < 0xfe, "Invalid STD item selector");
    }
    EnemyPool_StartStage(script);
    m_Stage.script = script;
    m_Stage.active = true;
    m_Stage.begun = true;
    return OK;
}

void Stage_End(void)
{
    memset(&m_Stage, 0, sizeof(m_Stage));
}

void Stage_Stop(void)
{
    ASSERT(m_Stage.begun);
    m_Stage.active = false;
}

bool Stage_IsActive(void)
{
    ASSERT(m_Stage.begun);
    return m_Stage.active;
}

void Stage_Update(const uint16_t frame, const bool midboss_active)
{
    ASSERT(m_Stage.begun);
    if (!m_Stage.active) {
        return;
    }
    const STAGE_WAVE *const wave = &m_Stage.script->waves[m_Stage.wave];
    if (wave->frame != frame) {
        return;
    }
    if (!midboss_active) {
        for (size_t i = 0; i < wave->spawn_count; i++) {
            const STAGE_SPAWN *const spawn =
                &m_Stage.script->spawns[wave->first_spawn + i];
            EnemyPool_Add(
                spawn->script, (MATH16_VECTOR) { spawn->x, spawn->y },
                spawn->item, spawn->subtype);
        }
    }
    m_Stage.wave++;
    if (m_Stage.wave == m_Stage.script->wave_count) {
        m_Stage.active = false;
    }
}
