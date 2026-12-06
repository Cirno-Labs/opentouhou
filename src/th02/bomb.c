#include "th02/bomb.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bullets.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/effects.h"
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

static const int8_t m_TypeCSpeeds[48] = {
    4, 3, 3, 2, 2, 1, 1, 0, 0, 2, 3, 2, 1, 0, 1, 2, 1, 0, 0, 0, 2, 3, 3, 2,
    3, 1, 2, 0, 0, 1, 1, 2, 2, 3, 1, 2, 3, 2, 1, 0, 1, 1, 2, 2, 3, 3, 4, 4,
};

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

static void M_Block(uint16_t offset)
{
    for (size_t row = 0; row < 16; row++) {
        Draw_ChargerWriteByte(offset, 255);
        Draw_ChargerWriteByte((uint16_t)(offset + 1), 255);
        offset = M_NextRow(offset);
    }
}

static void M_BombCirclePoint(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t top)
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
        Draw_ChargerWriteByte(offset, (uint8_t)rotated);
        Draw_ChargerWriteByte((uint16_t)(offset + 1), (uint8_t)(rotated >> 8));
        offset = M_NextRow(offset);
    }
}

static void M_Particle(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t top, const uint8_t image)
{
    ASSERT(image < 4);
    uint16_t offset = M_Offset(scroll, left, top);
    for (size_t row = 0; row < 8; row++) {
        Draw_ChargerWriteByte(offset, assets->particles[image][row]);
        offset = M_NextRow(offset);
    }
}

static void M_Smear(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t bottom)
{
    ASSERT(bottom <= 384);
    uint16_t offset = M_Offset(scroll, left, 16);
    int16_t y = 16;
    size_t row = 4;
    uint8_t mask = 255;
    do {
        Draw_ChargerWriteByte(offset, mask);
        offset = M_NextRow(offset);
        y++;
        if (y >= bottom) {
            mask = assets->particles[4][row++];
        }
    } while (row < 8);
}

static void M_BombTiles(
    const int16_t scroll, const int16_t left, const int16_t top,
    const uint8_t bits)
{
    uint16_t offset = M_Offset(scroll, left, top);
    for (uint8_t bit = 0; bit < 8; bit++) {
        if ((bits & (0x80u >> bit)) != 0) {
            M_Block(offset);
        }
        offset = (uint16_t)(offset + 2);
    }
}

static void M_DrawTransition(const int16_t scroll, const uint8_t frame[72])
{
    for (int16_t row = 0; row < 24; row++) {
        for (int16_t group = 0; group < 3; group++) {
            M_BombTiles(
                scroll, 32 + group * 128, 16 + row * 16,
                frame[row * 3 + group]);
        }
    }
}

static void M_Text(const BOMB_ASSETS *const assets, const uint8_t frame)
{
    ASSERT(assets->shot_type == SHOT_TYPE_DEFENSE && frame < 18);
    const uint8_t *source = assets->text[frame];
    const TEXT_GLYPH space = { .code = 0x20 };
    for (uint16_t y = 1; y <= 23; y++) {
        for (uint16_t x = 4; x < 52; x += 4) {
            for (uint16_t half = 0; half < 2; half++) {
                const uint8_t mask = half == 0 ? 0xf0 : 0x0f;
                const uint16_t attribute = (*source & mask) != 0 ? 0x45 : 0xe1;
                Text_PutGlyph(x + half * 2, y, &space, attribute);
                Text_PutGlyph(x + half * 2 + 1, y, &space, attribute);
            }
            source++;
        }
    }
}

static void M_Illustration(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t left,
    const int16_t top)
{
    ASSERT(g_DrawGrcg->mode == 0);
    const PI_IMAGE *const image = &assets->illustration;
    int16_t rolled = Math16_Wrap(top + scroll);
    if (rolled >= 400) {
        rolled -= 400;
    }
    Video_PutImage8(
        g_DrawClip, image->pixels, (int16_t)image->width,
        (int16_t)image->height, left, rolled);
}

typedef struct {
    bool (*update)(
        const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
        const uint8_t *transition_tail, bool fix_transition_overread);
    int16_t restore_frame;
} BOMB_STRATEGY;

static bool M_TypeA(
    const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
    const uint8_t *transition_tail, bool fix_transition_overread);
static bool M_TypeB(
    const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
    const uint8_t *transition_tail, bool fix_transition_overread);
static bool M_TypeC(
    const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
    const uint8_t *transition_tail, bool fix_transition_overread);

static const BOMB_STRATEGY m_Strategies[] = {
    { M_TypeA, 136 },
    { M_TypeB, 164 },
    { M_TypeC, 112 },
};

static void M_Clear(void)
{
    Bullets_RemoveAll();
}

static void M_BombCircle(
    const BOMB_ASSETS *const assets, const int16_t scroll, const int16_t radius,
    const uint8_t first_angle, const bool erase)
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
            M_BombCirclePoint(assets, scroll, left, top);
        }
    }
}

static void M_BombParticles(
    const BOMB_ASSETS *const assets, const int16_t scroll_line)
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
            m_Bomb.ages[i] - 1);
    }
}

static void M_Transition(
    const BOMB_ASSETS *const assets, const int16_t scroll_line,
    const uint8_t *const transition_tail, const bool fix_transition_overread)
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
    M_DrawTransition(scroll_line, frame);
}

static bool M_TypeA(
    const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    const int16_t frame = m_Bomb.frame;
    Draw_ChargerSetColor(0);
    if (frame == 1) {
        memcpy(m_Bomb.color_zero, g_Palette->colors[0], 3);
        memcpy(m_Bomb.color_three, g_Palette->colors[3], 3);
        Palette_SetColor(3, 64, 16, 64);
        Palette_Show();
    }
    if (frame < 32) {
        Draw_ChargerSetColor(3);
        M_Transition(
            assets, g_PlayfieldPages->scroll, transition_tail,
            fix_transition_overread);
    } else if (frame == 32) {
        Palette_SetColor(
            3, m_Bomb.color_three[0], m_Bomb.color_three[1],
            m_Bomb.color_three[2]);
        Palette_SetColor(0, 128, 0, 128);
        Palette_Show();
        m_Bomb.tile_modes[0] = g_Background->cache.mode;
        Background_SetMode(TILE_DISABLED);
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 0);
    } else if (frame < 136) {
        if (frame > 64) {
            Draw_ChargerSetColor(11);
        }
        const uint8_t color = frame > 64 ? 11 : 0;
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, color);
        Draw_ChargerDisable();
        if (frame <= 64) {
            const uint8_t value = (uint8_t)(256 - frame * 4);
            Palette_SetColor(0, value, 0, value);
            if (frame == 64) {
                Palette_SetTone(200);
                Palette_SetColor(0, 255, 255, 255);
            }
            Palette_Show();
        } else {
            Effects_AddSparks(g_PlayfieldPages->back, 212, 190, 50, 1, false);
            if (frame == 70) {
                Palette_SetTone(100);
            } else if (!reduce_effects || (frame & 1) != 0) {
                M_Illustration(assets, g_PlayfieldPages->scroll, 112, 90);
            }
            if (frame >= 86) {
                const uint8_t tint = frame % 3 != 0 ? 255 : 160;
                Palette_SetColor(0, tint, tint, tint);
                Palette_SetTone(frame * 2 - 72);
                if (frame > 111) {
                    *slowdown = 2;
                }
            }
        }
        if (frame < 86) {
            Draw_ChargerSetColor(15);
            if ((frame & 3) == 0) {
                Audio_PlayEffect(SOUND_EFFECT_BOMB_1);
            }
            M_BombParticles(assets, g_PlayfieldPages->scroll);
        }
        if (frame == 86) {
            Audio_PlayEffect(SOUND_EFFECT_BOMB_3);
        }
    } else if (frame == 136) {
        Palette_SetColor(
            0, m_Bomb.color_zero[0], m_Bomb.color_zero[1],
            m_Bomb.color_zero[2]);
        Palette_Show();
        Audio_PlayEffect(SOUND_EFFECT_BOMB_2);
        Background_SetMode(m_Bomb.tile_modes[0]);
        *slowdown = 1;
        Palette_SetTone(200);
        M_Clear();
    } else if (frame < 156) {
        Palette_SetTone(Math16_Wrap(880 - frame * 5));
    } else {
        Draw_ChargerDisable();
        return true;
    }
    Draw_ChargerDisable();
    return false;
}

static bool M_TypeB(
    const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    Draw_ChargerSetColor(15);
    if (m_Bomb.frame < 32) {
        M_Transition(
            assets, g_PlayfieldPages->scroll, transition_tail,
            fix_transition_overread);
    } else if (m_Bomb.frame == 32) {
        m_Bomb.row = 0;
        m_Bomb.tile_modes[1] = g_Background->cache.mode;
        Background_SetMode(TILE_DISABLED);
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
    } else if (m_Bomb.frame < 132) {
        if (m_Bomb.frame > 32 && (m_Bomb.frame & 3) == 0) {
            if ((m_Bomb.frame & 7) == 4) {
                Audio_PlayEffect(SOUND_EFFECT_BOMB_2);
            }
            M_Text(assets, m_Bomb.row);
            m_Bomb.row++;
            if (m_Bomb.row >= 18) {
                Hud_WipePlayfield();
                m_Bomb.frame = 132;
            }
        }
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
        Draw_ChargerSetColor(4);
        M_BombParticles(assets, g_PlayfieldPages->scroll);
    } else if (m_Bomb.frame < 164) {
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
        *slowdown = 2;
        if (!reduce_effects || (m_Bomb.frame & 1) != 0) {
            Draw_ChargerDisable();
            M_Illustration(assets, g_PlayfieldPages->scroll, 32, 84);
        }
        if ((m_Bomb.frame & 3) == 0) {
            Audio_PlayEffect(SOUND_EFFECT_BOMB_1);
        }
        const int16_t frame = m_Bomb.frame;
        const int16_t ring = frame <= 140 //
            ? frame - 132
            : frame <= 148 //
                ? frame - 140
                : frame <= 156 //
                    ? frame - 148
                    : frame - 156;
        Draw_ChargerSetColor(14);
        M_BombCircle(
            assets, g_PlayfieldPages->scroll, Math16_Wrap(ring * 32),
            (uint8_t)ring, false);
        Draw_ChargerDisable();
        Palette_SetTone(Math16_Wrap(596 - frame * 3));
    } else if (m_Bomb.frame == 164) {
        Audio_PlayEffect(SOUND_EFFECT_BOMB_2);
        Background_SetMode(m_Bomb.tile_modes[1]);
        *slowdown = 1;
        Palette_SetTone(200);
        M_Clear();
    } else if (m_Bomb.frame < 184) {
        Palette_SetTone(Math16_Wrap(1020 - m_Bomb.frame * 5));
    } else {
        Draw_ChargerDisable();
        return true;
    }
    Draw_ChargerDisable();
    return false;
}

static bool M_TypeC(
    const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    const int16_t frame = m_Bomb.frame;
    Draw_ChargerSetColor(2);
    if (frame < 32) {
        M_Transition(
            assets, g_PlayfieldPages->scroll, transition_tail,
            fix_transition_overread);
    } else if (frame == 32) {
        m_Bomb.tile_modes[2] = g_Background->cache.mode;
        Background_SetMode(TILE_DISABLED);
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 2);
        for (size_t i = 0; i < 48; i++) {
            m_Bomb.columns[i].y = 20;
        }
        Audio_PlayEffect(SOUND_EFFECT_BOMB_3);
    } else if (frame < 100) {
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 2);
        if (frame >= 80) {
            Palette_SetTone(Math16_Wrap(frame * 5 - 300));
            *slowdown = 2;
        }
        Draw_ChargerSetColor(14);
        M_BombParticles(assets, g_PlayfieldPages->scroll);
        Draw_ChargerSetColor(1);
        for (size_t i = 0; i < 48; i++) {
            m_Bomb.columns[i].y =
                Math16_Wrap(m_Bomb.columns[i].y + m_TypeCSpeeds[i]);
            M_Smear(
                assets, g_PlayfieldPages->scroll, (int16_t)(i * 8 + 32),
                m_Bomb.columns[i].y);
        }
    } else if (frame < 112) {
        Palette_SetTone(100);
        if ((frame & 1) != 0) {
            Draw_ChargerDisable();
            M_Illustration(assets, g_PlayfieldPages->scroll, 32, 16);
            Audio_PlayEffect(SOUND_EFFECT_BOMB_2);
        } else {
            Draw_ChargerSetColor(15);
            Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
        }
    } else if (frame == 112) {
        Background_SetMode(m_Bomb.tile_modes[2]);
        *slowdown = 1;
        Palette_SetTone(200);
        M_Clear();
    } else if (frame < 128) {
        Palette_SetTone(Math16_Wrap(740 - frame * 5));
    } else {
        Draw_ChargerDisable();
        return true;
    }
    Draw_ChargerDisable();
    return false;
}

static const BOMB_STRATEGY *M_Strategy(const uint8_t type)
{
    ASSERT(type < ARRAY_SIZE(m_Strategies));
    return &m_Strategies[type];
}

void Bomb_Init(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    Bullets_SetBombing(false);
}

void Bomb_BeginStage(void)
{
    m_Bomb.stage_bombs = 0;
    m_Bomb.active = 0;
    Bullets_SetBombing(false);
}

bool Bomb_Activate(void)
{
    if (m_Bomb.active != 0 || g_Score->bombs == 0) {
        return false;
    }
    m_Bomb.active = 1;
    Bullets_SetBombing(true);
    Score_UseBomb();
    Hud_DrawBombs(g_Score->bombs);
    m_Bomb.frame = 0;
    m_Bomb.stage_bombs++;
    Performance_CountBomb();
    Audio_PlayEffect(SOUND_EFFECT_ATTACK_START);
    m_Bomb.center = (ENTITY_POINT) { 220, 196 };
    m_Bomb.circle_frame = 0;
    m_Bomb.circle_done = 0;
    M_Clear();
    return true;
}

void Bomb_Invalidate(const BOMB_ASSETS *const assets)
{
    if (m_Bomb.active == 0) {
        return;
    }
    if (m_Bomb.circle_frame > 1) {
        m_Bomb.frame = Math16_Wrap(m_Bomb.frame - 1);
        M_BombCircle(
            assets, g_PlayfieldPages->scroll,
            Math16_Wrap(256 - m_Bomb.frame * 8), (uint8_t)m_Bomb.frame, true);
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
            Draw_ChargerSetColor(15);
            M_BombCircle(
                assets, g_PlayfieldPages->scroll,
                Math16_Wrap(256 - m_Bomb.frame * 8), (uint8_t)m_Bomb.frame,
                false);
            Draw_ChargerDisable();
        } else if (m_Bomb.circle_frame == 0) {
            m_Bomb.frame = 0;
            m_Bomb.circle_done++;
        }
    } else if (m_Bomb.circle_done == 1) {
        done = M_Strategy(assets->shot_type)
                   ->update(
                       assets, slowdown, reduce_effects, transition_tail,
                       fix_transition_overread);
    }
    if (done) {
        m_Bomb.active = 0;
        Bullets_SetBombing(false);
        Palette_SetTone(100);
    }
    return done;
}
