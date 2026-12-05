#include "tests/th03/fakes/extra.h"

#include "tests/th03/fakes/fake.h"

FAKE_EXTRA fake_Extra;

void Extra_Init(const uint8_t characters[2])
{
    Fake_Called("Extra_Init");
}

void Extra_BeginRound(void)
{
    Fake_Called("Extra_BeginRound");
}

void Extra_Add(
    const uint8_t owner, const MATH16_VECTOR center,
    const PLAYFIELD_FRAME *const frame)
{
    Fake_Called("Extra_Add");
}

void Extra_AddSpecial(
    const uint8_t owner, const MATH16_VECTOR center, const uint8_t angle,
    const uint8_t mode, const PLAYFIELD_FRAME *const frame)
{
    Fake_Called("Extra_AddSpecial");
    if (fake_Extra.special_count < FAKE_MAX_SPECIALS) {
        fake_Extra.specials[fake_Extra.special_count] = (FAKE_SPECIAL) {
            .owner = owner,
            .center = center,
            .angle = angle,
            .mode = mode,
        };
    }
    fake_Extra.special_count++;
}

void Extra_Update(const uint8_t owner, const EXTRA_INPUT *const input)
{
    Fake_Called("Extra_Update");
}

void Extra_Draw(
    const uint8_t owner, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra, const PI_IMAGE *const frame,
    const int16_t foreground_shift[2])
{
    Fake_Called("Extra_Draw");
}
