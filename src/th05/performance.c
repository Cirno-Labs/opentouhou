#include "th05/performance.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    uint8_t value;
    int8_t minimum;
    uint8_t maximum;
} PERFORMANCE;

static const PERFORMANCE m_Profiles[] = {
    { 32, 16, 32 }, { 32, 24, 40 }, { 44, 44, 54 },
    { 48, 48, 58 }, { 32, 32, 36 },
};

static PERFORMANCE m_Performance;
static bool m_Active;

void Performance_Begin(const uint8_t rank)
{
    ASSERT(!m_Active);
    ASSERT(rank < ARRAY_SIZE(m_Profiles));
    m_Performance = m_Profiles[rank];
    m_Active = true;
}

void Performance_End(void)
{
    memset(&m_Performance, 0, sizeof(m_Performance));
    m_Active = false;
}

void Performance_Raise(const int8_t amount)
{
    ASSERT(m_Active);
    const uint8_t value = (uint8_t)(m_Performance.value + (uint8_t)amount);
    m_Performance.value =
        value <= m_Performance.maximum ? value : m_Performance.maximum;
}

void Performance_Lower(const int8_t amount)
{
    ASSERT(m_Active);
    const int8_t value =
        (int8_t)(uint8_t)(m_Performance.value - (uint8_t)amount);
    m_Performance.value =
        value >= m_Performance.minimum ? value : m_Performance.minimum;
}

uint8_t Performance_GetValue(void)
{
    ASSERT(m_Active);
    return m_Performance.value;
}

void Performance_RecordMiss(void)
{
    ASSERT(m_Active);
    if (m_Performance.value > 38) {
        m_Performance.value = 38;
    }
    Performance_Lower(4);
}

uint8_t Performance_TuneSpeed(const uint8_t speed)
{
    ASSERT(m_Active);
    const uint8_t half = speed / 2;
    const uint16_t product = (uint16_t)(half * m_Performance.value);
    uint8_t value = (uint8_t)((product >> 5) + half);
    if (value > 128) {
        value = 128;
    }
    if (value < 8) {
        value = 8;
    }
    return value;
}
