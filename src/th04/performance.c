#include "th04/performance.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    uint8_t value;
    int8_t minimum;
    uint8_t maximum;
} PERFORMANCE;

static const PERFORMANCE m_Profiles[] = {
    { 16, 4, 16 },  { 16, 11, 24 }, { 20, 20, 32 },
    { 22, 22, 34 }, { 16, 16, 20 },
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
    if (m_Performance.value >= 22) {
        m_Performance.value = 21;
    }
    Performance_Lower(4);
}
