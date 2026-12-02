#include "th04/beeper.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

#define M_SAMPLE_RATE 48000

typedef struct {
    uint16_t words[257];
    uint16_t cursor;
} EFFECT;

static struct {
    EFFECT effects[16];
    uint32_t clock_hz;
    uint16_t timer_divisor;
    uint16_t quiet_divisor;
    uint16_t divisor;
    uint16_t count;
    uint16_t selected;
    uint16_t phase;
    uint64_t time;
    uint64_t next_irq;
    uint64_t reloaded;
    bool active;
    bool gate;
    bool initialized;
} m_Beeper;

static uint8_t M_Take(READER *const reader)
{
    if (Reader_Remaining(reader) == 0 || Reader_Failed(reader)) {
        return 255;
    }
    const uint8_t byte = Reader_ReadU8(reader);
    return Reader_Failed(reader) ? 255 : byte;
}

static bool M_IsDigit(const uint8_t byte)
{
    return byte >= '0' && byte <= '9';
}

static void M_Silence(const uint64_t time)
{
    m_Beeper.divisor = m_Beeper.quiet_divisor;
    m_Beeper.gate = false;
    m_Beeper.reloaded = time;
}

static void M_Tick(const uint64_t time)
{
    m_Beeper.phase = (uint16_t)(m_Beeper.phase + 1);
    if (m_Beeper.phase == 20) {
        m_Beeper.phase = 0;
    } else if ((m_Beeper.phase & 3) == 0 && m_Beeper.active) {
        EFFECT *const effect = &m_Beeper.effects[m_Beeper.selected - 1];
        ASSERT(effect->cursor / 2 < ARRAY_SIZE(effect->words));
        const uint16_t hz = effect->words[effect->cursor / 2];
        if (hz == 0) {
            effect->cursor = 0;
            m_Beeper.active = false;
            M_Silence(time);
        } else {
            effect->cursor = (uint16_t)(effect->cursor + 2);
            m_Beeper.divisor = hz <= m_Beeper.clock_hz / 65536
                ? 65535
                : (uint16_t)(m_Beeper.clock_hz / hz);
            m_Beeper.gate = true;
            m_Beeper.reloaded = time;
        }
    }
}

void Beeper_Init(const bool clock8)
{
    ASSERT(!m_Beeper.initialized);
    memset(&m_Beeper, 0, sizeof(m_Beeper));
    m_Beeper.clock_hz = clock8 ? 1996800 : 2457600;
    m_Beeper.timer_divisor = clock8 ? 1996 : 2458;
    m_Beeper.quiet_divisor = clock8 ? 998 : 1229;
    m_Beeper.divisor = m_Beeper.quiet_divisor;
    m_Beeper.next_irq = (uint64_t)m_Beeper.timer_divisor * M_SAMPLE_RATE;
    m_Beeper.initialized = true;
}

void Beeper_Shutdown(void)
{
    memset(&m_Beeper, 0, sizeof(m_Beeper));
}

RESULT Beeper_Read(READER *const reader)
{
    ASSERT(m_Beeper.initialized);
    FAIL_IF(
        Reader_Remaining(reader) > 65534
            || m_Beeper.count >= ARRAY_SIZE(m_Beeper.effects),
        "Beeper input exceeds owned storage");
    const uint16_t before = m_Beeper.count;
    m_Beeper.effects[m_Beeper.count].cursor = 0;
    uint16_t length = 0;
    while (true) {
        uint8_t byte = M_Take(reader);
        while (true) {
            if (byte == ';') {
                do {
                    byte = M_Take(reader);
                } while (byte != '\n' && byte != 255);
            }
            if (M_IsDigit(byte) || byte == 255) {
                break;
            }
            byte = M_Take(reader);
        }
        uint16_t value = 0;
        while (M_IsDigit(byte)) {
            value = (uint16_t)(value * 10u + byte - '0');
            byte = M_Take(reader);
        }
        if (byte == 255) {
            break;
        }
        EFFECT *const effect = &m_Beeper.effects[m_Beeper.count];
        effect->words[effect->cursor / 2] = value;
        effect->cursor = (uint16_t)(effect->cursor + 2);
        if (value == 0 || ++length == 256) {
            effect->words[effect->cursor / 2] = 0;
            length = 0;
            m_Beeper.count++;
            if (m_Beeper.count == ARRAY_SIZE(m_Beeper.effects)) {
                break;
            }
            m_Beeper.effects[m_Beeper.count].cursor = 0;
        }
    }
    MUST(Reader_Result(reader));
    FAIL_IF(m_Beeper.count == before, "No complete EFS effect");
    return OK;
}

RESULT Beeper_Play(const int16_t effect)
{
    ASSERT(m_Beeper.initialized);
    FAIL_IF(
        effect < 1 || effect > m_Beeper.count,
        "Beeper effect outside loaded bank");
    M_Silence(m_Beeper.time);
    m_Beeper.selected = (uint16_t)effect;
    m_Beeper.effects[effect - 1].cursor = 0;
    m_Beeper.active = true;
    return OK;
}

void Beeper_Render(int16_t *const out, const size_t frames)
{
    ASSERT(m_Beeper.initialized);
    for (size_t i = 0; i < frames; i++) {
        m_Beeper.time += m_Beeper.clock_hz;
        while (m_Beeper.next_irq <= m_Beeper.time) {
            M_Tick(m_Beeper.next_irq);
            m_Beeper.next_irq +=
                (uint64_t)m_Beeper.timer_divisor * M_SAMPLE_RATE;
        }
        if (out != nullptr) {
            const uint64_t period = (uint64_t)m_Beeper.divisor * M_SAMPLE_RATE;
            const uint64_t high =
                (uint64_t)((m_Beeper.divisor + 1) / 2) * M_SAMPLE_RATE;
            out[i] = !m_Beeper.gate //
                ? 0
                : (m_Beeper.time - m_Beeper.reloaded) % period < high //
                    ? 8192
                    : -8192;
        }
    }
}
