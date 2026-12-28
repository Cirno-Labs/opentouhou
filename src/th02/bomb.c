#include "th02/bomb.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bullet_pool.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"
#include "th02/hud.h"
#include "th02/performance.h"
#include "th02/score.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static BOMB m_Bomb;
const BOMB *const g_Bomb = &m_Bomb;

static uint16_t M_Offset(
    const int16_t scroll, const int16_t left, const int16_t top)
{
    int16_t rolled = Math16_Wrap(top + scroll);
    if (rolled >= 400) {
        rolled -= 400;
    }
    const uint16_t scaled = (uint16_t)((uint16_t)rolled << 6);
    const int32_t column = left / 8 - (left % 8 < 0);
    return (uint16_t)(column + scaled + (scaled >> 2));
}

static uint16_t M_NextRow(const uint16_t offset)
{
    uint16_t next = (uint16_t)(offset + 80);
    if ((int16_t)next >= 32000) {
        next -= 32000;
    }
    return next;
}

static void M_Block(uint16_t offset, const uint8_t color)
{
    for (size_t row = 0; row < 16; row++) {
        Draw_MaskByte(offset, 255, color);
        Draw_MaskByte((uint16_t)(offset + 1), 255, color);
        offset = M_NextRow(offset);
    }
}

static void M_BombCirclePoint(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t top, const uint8_t color)
{
    if (left <= 24 || left >= 416 || top <= 8 || top >= 384) {
        return;
    }
    uint16_t offset = M_Offset(scroll, left, top);
    const uint8_t shift = (uint16_t)left & 7;
    for (size_t row = 0; row < 8; row++) {
        const uint16_t bits = assets->particles[4][row];
        const uint16_t rotated =
            (uint16_t)((bits >> shift) | (bits << (16 - shift)));
        Draw_MaskByte(offset, (uint8_t)rotated, color);
        Draw_MaskByte((uint16_t)(offset + 1), (uint8_t)(rotated >> 8), color);
        offset = M_NextRow(offset);
    }
}

static void M_Particle(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t top, const uint8_t image, const uint8_t color)
{
    ASSERT(image < 4);
    uint16_t offset = M_Offset(scroll, left, top);
    for (size_t row = 0; row < 8; row++) {
        Draw_MaskByte(offset, assets->particles[image][row], color);
        offset = M_NextRow(offset);
    }
}

void Bomb_Smear(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t bottom, const uint8_t color)
{
    ASSERT(bottom <= 384);
    uint16_t offset = M_Offset(scroll, left, 16);
    int16_t y = 16;
    size_t row = 4;
    uint8_t mask = 255;
    do {
        Draw_MaskByte(offset, mask, color);
        offset = M_NextRow(offset);
        y++;
        if (y >= bottom) {
            mask = assets->particles[4][row++];
        }
    } while (row < 8);
}

static void M_BombTiles(
    const int16_t scroll, const int16_t left, const int16_t top,
    const uint8_t bits, const uint8_t color)
{
    uint16_t offset = M_Offset(scroll, left, top);
    for (uint8_t bit = 0; bit < 8; bit++) {
        if ((bits & (0x80u >> bit)) != 0) {
            M_Block(offset, color);
        }
        offset = (uint16_t)(offset + 2);
    }
}

static void M_DrawTransition(
    const int16_t scroll, const uint8_t frame[72], const uint8_t color)
{
    for (int16_t row = 0; row < 24; row++) {
        for (int16_t group = 0; group < 3; group++) {
            M_BombTiles(
                scroll, 32 + group * 128, 16 + row * 16, frame[row * 3 + group],
                color);
        }
    }
}

void Bomb_PutIllustration(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t top)
{
    const PI_IMAGE *const image = &assets->illustration;
    int16_t rolled = Math16_Wrap(top + scroll);
    if (rolled >= 400) {
        rolled -= 400;
    }
    Video_PutImage8(
        g_DrawClip, image->pixels, (int16_t)image->width,
        (int16_t)image->height, left, rolled);
}

void Bomb_Circle(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t radius,
    const uint8_t first_angle, const bool erase, const uint8_t color)
{
    uint8_t angle = first_angle;
    for (size_t i = 0; i < 64; i++, angle = (uint8_t)(angle + 4)) {
        const int16_t left = Math16_PolarX(m_Bomb.center.x, radius, angle);
        const int16_t top = Math16_PolarY(m_Bomb.center.y, radius, angle);
        if (erase) {
            if (top > 8 && top < 384) {
                Background_Mark(scroll, left, top, 8, 8);
            }
        } else {
            M_BombCirclePoint(assets, scroll, left, top, color);
        }
    }
}

void Bomb_Particles(
    const BOMB_ASSETS *const assets, const int16_t scroll_line,
    const uint8_t color)
{
    const size_t first = ((uint16_t)m_Bomb.frame & 15) * 2;
    for (size_t i = first; i < first + 2; i++) {
        m_Bomb.particles[i].x = Random_RingU16() % 384 + 32;
        m_Bomb.particles[i].y = Random_RingU16() % 368 + 16;
        m_Bomb.ages[i] = 1;
    }
    for (size_t i = 0; i < 32; i++) {
        if (m_Bomb.ages[i] == 0) {
            continue;
        }
        if (((uint16_t)m_Bomb.frame & 3) == (i & 3)) {
            m_Bomb.ages[i]++;
            if (m_Bomb.ages[i] >= 5) {
                m_Bomb.ages[i] = 0;
                continue;
            }
        }
        M_Particle(
            assets, scroll_line, m_Bomb.particles[i].x, m_Bomb.particles[i].y,
            m_Bomb.ages[i] - 1, color);
    }
}

void Bomb_Transition(
    const BOMB_ASSETS *const assets, const int16_t scroll_line,
    const uint8_t *const transition_tail, const bool fix_transition_overread,
    const uint8_t color)
{
    const int16_t image = (m_Bomb.frame - 1) / 2;
    ASSERT(m_Bomb.frame >= 1 && image <= 15);
    const uint8_t *frame;
    if (image == 15) {
        if (fix_transition_overread) {
            return;
        }
        ASSERT(transition_tail != nullptr);
        frame = transition_tail;
    } else {
        frame = (const uint8_t *)assets->transition[image];
    }
    M_DrawTransition(scroll_line, frame, color);
}

static const BOMB_STRATEGY *const m_Strategies[] = {
    [SHOT_TYPE_MOBILITY] = &g_BombMobility,
    [SHOT_TYPE_DEFENSE] = &g_BombDefense,
    [SHOT_TYPE_ATTACK] = &g_BombAttack,
};

static const BOMB_STRATEGY *M_Strategy(const uint8_t type)
{
    ASSERT(type < ARRAY_SIZE(m_Strategies));
    return m_Strategies[type];
}

void Bomb_Init(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    BulletPool_SetBombing(false);
}

void Bomb_BeginStage(void)
{
    m_Bomb.stage_bombs = 0;
    m_Bomb.active = 0;
    BulletPool_SetBombing(false);
}

bool Bomb_Activate(void)
{
    if (m_Bomb.active != 0 || g_Score->bombs == 0) {
        return false;
    }
    m_Bomb.active = 1;
    BulletPool_SetBombing(true);
    Score_UseBomb();
    Hud_DrawBombs(g_Score->bombs);
    m_Bomb.frame = 0;
    m_Bomb.stage_bombs++;
    Performance_CountBomb();
    Audio_PlayEffect(AUDIO_EFFECT_ATTACK_START);
    m_Bomb.center = (ENTITY_POINT) { 220, 196 };
    m_Bomb.circle_frame = 0;
    m_Bomb.circle_done = 0;
    BulletPool_RemoveAll();
    return true;
}

void Bomb_Invalidate(const BOMB_ASSETS *const assets)
{
    if (m_Bomb.active == 0) {
        return;
    }
    if (m_Bomb.circle_frame > 1) {
        m_Bomb.frame = Math16_Wrap(m_Bomb.frame - 1);
        Bomb_Circle(
            assets, g_PlayfieldPages->scroll,
            Math16_Wrap(256 - m_Bomb.frame * 8), (uint8_t)m_Bomb.frame, true,
            0);
        if (m_Bomb.frame >= 32) {
            m_Bomb.circle_frame = 0;
        }
        m_Bomb.frame = Math16_Wrap(m_Bomb.frame + 1);
    }
    if (m_Bomb.circle_done == 1 && m_Bomb.frame <= 32) {
        Background_MarkAll();
    }
    const int16_t restore = M_Strategy(assets->shot_type)->restore_frame;
    if (m_Bomb.frame == restore || m_Bomb.frame == restore + 1) {
        Background_MarkAll();
    }
}

bool Bomb_Update(
    const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    if (m_Bomb.active == 0) {
        return false;
    }
    ASSERT(g_PlayfieldPages->back < 2);
    m_Bomb.frame = Math16_Wrap(m_Bomb.frame + 1);
    bool done = false;
    if (m_Bomb.circle_done == 0) {
        if (m_Bomb.frame <= 32) {
            m_Bomb.circle_frame = Math16_Wrap(m_Bomb.circle_frame + 1);
            m_Bomb.page_scroll[g_PlayfieldPages->back] =
                g_PlayfieldPages->scroll;
            Bomb_Circle(
                assets, g_PlayfieldPages->scroll,
                Math16_Wrap(256 - m_Bomb.frame * 8), (uint8_t)m_Bomb.frame,
                false, 15);
        } else if (m_Bomb.circle_frame == 0) {
            m_Bomb.frame = 0;
            m_Bomb.circle_done++;
        }
    } else if (m_Bomb.circle_done == 1) {
        done = M_Strategy(assets->shot_type)
                   ->update(
                       &m_Bomb, assets, slowdown, reduce_effects,
                       transition_tail, fix_transition_overread);
    }
    if (done) {
        m_Bomb.active = 0;
        BulletPool_SetBombing(false);
        Palette_SetTone(100);
    }
    return done;
}
