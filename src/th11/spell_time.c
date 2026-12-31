#include "th11/spell_time.h"

// A code holds three decimal fields. From the sixth digit up, it holds the
// seconds plus the hundredths plus 22, which checks the other two. The
// third and fourth digits hold the seconds plus 66, and the lowest two the
// hundredths plus 33.
static SPELL_TIME M_GetFields(const int32_t code)
{
    return (SPELL_TIME) {
        ((code / 100) % 100 + 34) % 100,
        (code % 100 + 67) % 100,
    };
}

int32_t SpellTime_Encode(const int32_t seconds, const int32_t hundredths)
{
    uint32_t value = ((uint32_t)hundredths + (uint32_t)seconds) * 1000u;
    value += (uint32_t)seconds + 0x5632u;
    value *= 100u;
    const int32_t low = (int32_t)((uint32_t)hundredths + 33u) % 100;
    return (int32_t)(value + (uint32_t)low);
}

bool SpellTime_IsValid(const int32_t code)
{
    const SPELL_TIME time = M_GetFields(code);
    return code / 100000 - 22 == time.seconds + time.hundredths;
}

SPELL_TIME SpellTime_Decode(const int32_t code)
{
    if (!SpellTime_IsValid(code)) {
        return (SPELL_TIME) { 999, 99 };
    }
    return M_GetFields(code);
}
