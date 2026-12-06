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

const EXTRA_STRATEGY g_ExtraReimu = {};
const EXTRA_STRATEGY g_ExtraMima = {};
const EXTRA_STRATEGY g_ExtraMarisa = {};
const EXTRA_STRATEGY g_ExtraEllen = {};
const EXTRA_STRATEGY g_ExtraKotohime = {};
const EXTRA_STRATEGY g_ExtraKana = {};
const EXTRA_STRATEGY g_ExtraRikako = {};
const EXTRA_STRATEGY g_ExtraChiyuri = {};
const EXTRA_STRATEGY g_ExtraYumemi = {};

int16_t Extra_ScreenX(
    const int16_t x, const uint8_t player, const int16_t shifts[2])
{
    Fake_Called("Extra_ScreenX");
    return 0;
}

void Extra_Advance(MATH16_VECTOR *const p, const MATH16_VECTOR v)
{
    Fake_Called("Extra_Advance");
}

bool Extra_Outside(const MATH16_VECTOR p, const int16_t radius)
{
    Fake_Called("Extra_Outside");
    return false;
}

void Extra_FlyInit(
    EXTRA *const e, const MATH16_VECTOR from, const MATH16_VECTOR target,
    const uint8_t player, const int16_t speed,
    const PLAYFIELD_FRAME *const frame)
{
    Fake_Called("Extra_FlyInit");
}

bool Extra_FlyUpdate(EXTRA *const e, const uint8_t owner)
{
    Fake_Called("Extra_FlyUpdate");
    return false;
}

uint8_t Extra_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const EXTRA_INPUT *const input)
{
    Fake_Called("Extra_Hit");
    return 0;
}

void Extra_Clover(const uint8_t player, const MATH16_VECTOR center)
{
    Fake_Called("Extra_Clover");
}

void Extra_AddBullets(const uint8_t owner, const EXTRA_INPUT *const input)
{
    Fake_Called("Extra_AddBullets");
}

void Extra_Sprite(
    const PI_IMAGE *const picture, const uint16_t source_x,
    const uint16_t source_y, const uint16_t width, const uint16_t height,
    const int16_t left, const int16_t top, const CLIP *const clip)
{
    Fake_Called("Extra_Sprite");
}

MATH16_VECTOR Extra_Position(
    const EXTRA *const e, const int16_t foreground_shift[2])
{
    Fake_Called("Extra_Position");
    return (MATH16_VECTOR) {};
}
