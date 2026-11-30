#include "th03/gauge.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    GAUGE_IDLE = 0,
    GAUGE_BULLET_INIT = 3,
    GAUGE_BOSS = 5,
} GAUGE_STATE;

typedef struct {
    uint8_t current;
    uint8_t next;
    uint8_t level;
    uint8_t warning;
    uint8_t boss_attacks;
    uint8_t boss_reversals;
    uint8_t boss_panics;
    bool panic;
} GAUGE_PLAYER;

typedef struct {
    GAUGE_PLAYER players[2];
    uint16_t boss_threshold;
    uint8_t boss_launcher;
    uint8_t boss_level;
} GAUGE;

static GAUGE m_Gauge;

void Gauge_Init(void)
{
    memset(&m_Gauge, 0, sizeof(m_Gauge));
}

void Gauge_BeginRound(const uint8_t levels[2], const uint8_t boss_level)
{
    m_Gauge.boss_launcher = 255;
    m_Gauge.boss_threshold = 5120;
    m_Gauge.boss_level = boss_level;
    for (uint8_t i = 0; i < 2; i++) {
        GAUGE_PLAYER *const player = &m_Gauge.players[i];
        player->current = 0;
        player->warning = 0;
        player->level = levels[i];
        player->boss_attacks = 0;
        player->boss_reversals = 0;
        player->boss_panics = 0;
    }
}

bool Gauge_CheckCombo(const uint8_t index, const uint16_t points)
{
    ASSERT(index < 2);
    GAUGE_PLAYER *const player = &m_Gauge.players[index];
    if (points < m_Gauge.boss_threshold) {
        player->panic = false;
        return false;
    }
    if (player->warning != 0) {
        return false;
    }
    if (m_Gauge.boss_launcher != index) {
        if (player->current == GAUGE_BOSS) {
            return false;
        }
        player->next = GAUGE_BOSS;
        player->warning = 1;
        m_Gauge.boss_threshold += 5120;
        if (m_Gauge.boss_level < 16) {
            m_Gauge.boss_level++;
        }
        if (m_Gauge.boss_launcher == 255) {
            player->boss_attacks++;
        } else {
            player->boss_reversals++;
        }
        return true;
    }
    if (points >= 30000 && !player->panic && player->current == GAUGE_IDLE) {
        player->next = GAUGE_BULLET_INIT;
        player->warning = 1;
        player->panic = true;
        player->level = player->level > 13 ? 16 : player->level + 3;
        player->boss_panics++;
    }
    return false;
}

bool Gauge_BlocksTransfer(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Gauge.players[player].current != 0;
}
