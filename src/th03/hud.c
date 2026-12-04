#include "th03/hud.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/random.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

typedef enum {
    HUD_INTRO_STOPPED,
    HUD_INTRO_RESET,
    HUD_INTRO_RUNNING,
} HUD_INTRO_STATE;

typedef enum {
    HUD_INTRO_SLIDE,
    HUD_INTRO_BANNER,
    HUD_INTRO_CREATE_STARS,
    HUD_INTRO_MOVE_STARS,
    HUD_INTRO_FINISH,
} HUD_INTRO_PHASE;

typedef struct {
    MATH16_VECTOR center;
    int16_t velocity;
    uint8_t angle;
    uint8_t active;
    uint8_t turn_early;
    uint8_t turn_late;
} HUD_PARTICLE;

typedef struct {
    HUD_PARTICLE particles[128];
    HUD_INTRO_STATE state;
    HUD_INTRO_PHASE phase;
    int16_t frame;
    int16_t left;
    uint8_t image;
} HUD_INTRO_VIEW;

typedef enum {
    WARNING_IDLE,
    WARNING_PORTRAIT,
    WARNING_FADE,
} WARNING_PHASE;

typedef struct {
    WARNING_PHASE phase;
    uint8_t frame;
    uint8_t brightness;
    bool fading_out;
} WARNING;

typedef struct {
    WARNING players[2];
    uint8_t flash_frame;
} WARNINGS;

typedef enum {
    TRANSITION_NONE,
    TRANSITION_COVER,
    TRANSITION_UNCOVER,
} TRANSITION_PHASE;

typedef struct {
    MATH16_VECTOR vertices[4];
    TRANSITION_PHASE phase;
    uint8_t frame;
    bool midpoint;
} TRANSITION;

typedef struct {
    HUD_INTRO_VIEW view;
    uint8_t number;
    bool story;
} HUD;

static HUD m_Hud;
static WARNINGS m_Warnings;
static TRANSITION m_Transition;

static const uint8_t m_PerilGlyphs[] = {
    141, 142, 143, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156,
};

static void M_Level(const TEXT_GLYPH gaiji[256], const uint8_t player)
{
    const GAUGE_LEVELS levels = Gauge_GetLevels();
    const uint8_t boss = levels.boss >= 16 ? levels.boss - 1 : levels.boss;
    Text_PutGlyph(
        2 + player * 40, 24, &gaiji[31 + levels.players[player]], TEXT_GREEN);
    Text_PutGlyph(36 + player * 40, 24, &gaiji[32 + boss], TEXT_RED);
}

static void M_GaugeBar(int16_t left, int16_t width, const uint8_t color)
{
    if (width <= 0) {
        return;
    }
    const CLIP screen = { 0, 0, 639, 399 };
    width += left & 15;
    left &= ~15;
    Draw_BoxFill(&screen, left, 194, left + width - 1, 197, color);
}

static void M_Strip(
    const BFNT *const patterns, int16_t left, const int16_t top,
    const uint8_t image, const uint8_t row)
{
    const uint8_t *const pixels = patterns->pixels + image * 32 * 16 + row * 32;
    for (uint8_t column = 0; column < 4; column++, left += 8) {
        if (left >= 624) {
            break;
        }
        if (left < 0) {
            continue;
        }
        for (uint8_t bit = 0; bit < 8; bit++) {
            if ((pixels[column * 8 + bit] & 2) != 0) {
                Draw_Pixel(left + bit, top, 15);
            }
        }
    }
}

static void M_WarningText(
    const uint8_t player, const TEXT_GLYPH gaiji[256], const uint8_t attribute)
{
    const GAUGE_WARNING warning = Gauge_GetWarning(player);
    const uint8_t x = player == 0 ? 44 : 4;
    for (uint8_t row = 0; row < 3; row++) {
        for (uint8_t i = 0; i < 16; i++) {
            Text_PutGlyph(
                x + i * 2, 11 + row, &gaiji[0x50 + row * 16 + i], attribute);
        }
    }
    for (uint8_t i = 0; i < 11; i++) {
        Text_PutGlyph(x + 4 + i * 2, 14, &gaiji[130 + i], attribute);
    }
    for (uint8_t i = 0; i < 8; i++) {
        const uint8_t index =
            warning.attack == GAUGE_ATTACK_BOSS && i < 3 ? 208 + i : 199 + i;
        Text_PutGlyph(x + 6 + i * 2, 15, &gaiji[index], attribute);
    }
    Text_PutGlyph(x + 23, 15, &gaiji[warning.level + 31], TEXT_WHITE);
    for (uint8_t i = 0; i < ARRAY_SIZE(m_PerilGlyphs); i++) {
        Text_PutGlyph(x + 4 + i * 2, 16, &gaiji[m_PerilGlyphs[i]], attribute);
    }
}

static void M_ClearWarning(const uint8_t player)
{
    const TEXT_GLYPH blank = { .advance = 8 };
    const uint8_t x = player == 0 ? 44 : 4;
    for (uint8_t row = 11; row <= 16; row++) {
        for (uint8_t i = 0; i < 32; i++) {
            Text_PutGlyph(x + i, row, &blank, TEXT_WHITE);
        }
    }
}

static void M_RestoreWarning(const uint8_t player, const GFX_COLOR palette[16])
{
    const uint8_t other = player ^ 1;
    Palette_SetColor(
        other, palette[other].red, palette[other].green, palette[other].blue);
}

void Hud_Init(void)
{
    memset(&m_Hud, 0, sizeof(m_Hud));
    memset(&m_Warnings, 0, sizeof(m_Warnings));
    memset(&m_Transition, 0, sizeof(m_Transition));
    m_Warnings.flash_frame = 27;
}

void Hud_Wipe(void)
{
    Text_Clear(TEXT_BLACK | TEXT_REVERSE);
    Text_FillAttributes(2, 1, 37, 24, TEXT_WHITE);
    Text_FillAttributes(42, 1, 77, 24, TEXT_WHITE);
}

void Hud_DrawHearts(const TEXT_GLYPH gaiji[256], const uint8_t player)
{
    ASSERT(player < 2);
    const int8_t hearts = Player_GetHud(player).halfhearts;
    for (uint8_t i = 0; i < 10; i += 2) {
        const uint8_t image = hearts - i >= 2 ? 5 : hearts - i == 1 ? 6 : 4;
        Text_PutGlyph(15 + player * 40 + i, 1, &gaiji[image], TEXT_WHITE);
    }
}

void Hud_DrawBombs(const TEXT_GLYPH gaiji[256], const uint8_t player)
{
    ASSERT(player < 2);
    const uint8_t bombs = Player_GetHud(player).bombs;
    int16_t x = player == 0 ? 36 : 42;
    const int16_t step = player == 0 ? -2 : 2;
    for (uint8_t i = 0; i < bombs; i++, x += step) {
        Text_PutGlyph((uint8_t)x, 23, &gaiji[7], TEXT_WHITE);
    }
    Text_PutGlyph((uint8_t)x, 23, &gaiji[207], TEXT_WHITE);
}

void Hud_DrawWins(
    const TEXT_GLYPH gaiji[256], const uint8_t player, const uint8_t wins)
{
    ASSERT(player < 2);
    for (uint8_t i = 0; i < wins; i++) {
        Text_PutGlyph(2 + player * 40 + i * 2, 1, &gaiji[9], TEXT_WHITE);
    }
}

void Hud_DrawStatic(
    const TEXT_GLYPH gaiji[256], const SESSION *const session,
    const uint8_t wins[2])
{
    for (uint8_t p = 0; p < 2; p++) {
        Hud_DrawHearts(gaiji, p);
        Hud_DrawBombs(gaiji, p);
        Hud_DrawWins(gaiji, p, wins[p]);
        M_Level(gaiji, p);
    }
    if (session->mode == SESSION_STORY) {
        Hud_DrawLives(gaiji, session->lives);
    }
}

void Hud_DrawGauges(const PI_IMAGE *const enemy, const uint16_t result_frame)
{
    ASSERT(enemy->width == 640 && enemy->height == 192);
    const CLIP screen = { 0, 0, 639, 399 };
    PLAYER_HUD players[2];
    for (uint8_t p = 0; p < 2; p++) {
        players[p] = Player_GetHud(p);
        for (uint8_t y = 0; y < 8; y++) {
            for (uint16_t x = 0; x < 288; x++) {
                Draw_Pixel(
                    16 + p * 320 + x, 192 + y,
                    enemy->pixels[(176 + y * 2) * 640 + 320 + x]);
            }
        }
    }
    for (uint8_t p = 0; p < 2; p++) {
        if (players[p].hyper_active && (result_frame & 1) != 0) {
            const uint8_t level = players[p].gauge_available >> 10;
            const uint8_t color = level == 1 ? 8 : level == 2 ? 12 : 6;
            Draw_BoxFill(&screen, 16 + p * 320, 192, 303 + p * 320, 199, color);
        }
    }
    for (uint8_t p = 0; p < 2; p++) {
        const int16_t charged = players[p].gauge_charged >> 4;
        const int16_t available = players[p].gauge_available >> 4;
        const uint8_t color =
            players[p].hyper_active && (result_frame & 1) == 0 ? 15 : 9;
        M_GaugeBar(32 + p * 320 + charged, available - charged, color);
    }
    for (uint8_t p = 0; p < 2; p++) {
        const int16_t charged = players[p].gauge_charged >> 4;
        const uint8_t color = charged < 64 //
            ? 15
            : charged < 128 //
                ? 10
                : charged < 192 //
                    ? 8
                    : charged < 255 //
                        ? 6
                        : 12;
        M_GaugeBar(32 + p * 320, charged, color);
    }
}

void Hud_DrawLives(const TEXT_GLYPH gaiji[256], const uint8_t lives)
{
    for (uint8_t i = 0; i < lives; i++) {
        const int16_t column = 36 - i * 2;
        Text_PutGlyph((uint8_t)column, 2, &gaiji[2], TEXT_WHITE);
    }
}

void Hud_BeginRound(const SESSION_MODE mode, const uint8_t number)
{
    ASSERT(number < 10);
    m_Transition.frame = 0;
    m_Transition.midpoint = false;
    m_Hud.story = mode == SESSION_STORY;
    m_Hud.number = number;
    m_Hud.view.state = HUD_INTRO_RESET;
    for (size_t p = 0; p < 2; p++) {
        m_Warnings.players[p].phase = WARNING_IDLE;
        m_Warnings.players[p].frame = 0;
    }
    m_Warnings.flash_frame = 27;
}

bool Hud_IsIntroActive(void)
{
    return m_Hud.view.state != HUD_INTRO_STOPPED;
}

void Hud_UpdateIntro(void)
{
    HUD_INTRO_VIEW *const view = &m_Hud.view;
    if (view->state == HUD_INTRO_RESET) {
        view->frame = 0;
        for (int16_t i = 0; i < 16; i++) {
            HUD_PARTICLE *const particle = &view->particles[i];
            particle->center = (MATH16_VECTOR) { -288 + i * 8, 84 + i };
            particle->velocity = 8;
            particle->active = 1;
        }
        view->phase = HUD_INTRO_SLIDE;
        view->image = m_Hud.story ? 0 : 4;
        view->state = HUD_INTRO_RUNNING;
        view->left = 0;
    }
    switch (view->phase) {
    case HUD_INTRO_SLIDE:
        for (size_t i = 0; i < 16; i++) {
            HUD_PARTICLE *const particle = &view->particles[i];
            if (particle->active == 0) {
                continue;
            }
            particle->center.x =
                Math16_Wrap(particle->center.x + particle->velocity);
            if (particle->active == 1) {
                if (particle->center.x >= 96) {
                    particle->active = 2;
                }
            } else if (particle->center.x <= 64) {
                particle->center.x = 64;
                particle->active = 0;
                if (i == 0) {
                    view->phase = HUD_INTRO_BANNER;
                }
            } else {
                particle->velocity = Math16_Wrap(particle->velocity - 1);
            }
        }
        break;
    case HUD_INTRO_BANNER:
        view->frame = Math16_Wrap(view->frame + 1);
        if (view->frame > 86) {
            view->phase = HUD_INTRO_CREATE_STARS;
        }
        break;
    case HUD_INTRO_CREATE_STARS:
        for (uint8_t side = 0; side < 2; side++) {
            for (uint8_t i = 0; i < 64; i++) {
                HUD_PARTICLE *const particle = &view->particles[side * 64 + i];
                particle->center.x = (side == 0 ? 0x600 : 0x1a00) + i * 32;
                particle->center.y = (Random_RingU16() & 511) + 0xa80;
                particle->angle = (uint8_t)Random_RingU16();
                particle->turn_early = Random_U15() % 3;
                particle->turn_late = Random_U15() % 3;
                particle->active = 1;
            }
        }
        view->phase = HUD_INTRO_MOVE_STARS;
        view->frame = 0;
        break;
    case HUD_INTRO_MOVE_STARS:
        view->frame = Math16_Wrap(view->frame + 1);
        if (view->frame >= 64) {
            view->phase = HUD_INTRO_FINISH;
        }
        for (size_t i = 0; i < 128; i++) {
            HUD_PARTICLE *const particle = &view->particles[i];
            if (particle->active == 0) {
                continue;
            }
            particle->center.x = Math16_Wrap(
                particle->center.x + Math16_PolarX(0, 80, particle->angle));
            particle->center.y = Math16_Wrap(
                particle->center.y + Math16_PolarY(0, 80, particle->angle));
            if (particle->center.x < 0 || particle->center.x >= 0x2700
                || particle->center.y < 0 || particle->center.y >= 0x1800) {
                particle->active = 0;
            } else {
                const int16_t turn = view->frame < 32 //
                    ? particle->turn_early
                    : particle->turn_late;
                particle->angle = (uint8_t)(particle->angle + (turn - 1) * 4);
            }
        }
        break;
    case HUD_INTRO_FINISH:
        view->state = HUD_INTRO_STOPPED;
        break;
    }
}

void Hud_DrawIntro(const BFNT *const patterns)
{
    HUD_INTRO_VIEW *const view = &m_Hud.view;
    if (view->state != HUD_INTRO_RUNNING) {
        return;
    }
    ASSERT(
        patterns->width == 32 && patterns->height == 16
        && patterns->count == 22);
    switch (view->phase) {
    case HUD_INTRO_SLIDE:
        for (uint8_t i = 0; i < 16; i++) {
            const HUD_PARTICLE *const particle = &view->particles[i];
            for (uint8_t part = 0; part < 4; part++) {
                M_Strip(
                    patterns, particle->center.x + part * 32,
                    particle->center.y, view->image + part, i);
                M_Strip(
                    patterns, 544 - particle->center.x - part * 32,
                    particle->center.y, view->image + 3 - part, i);
            }
        }
        view->left = view->particles[15].center.x;
        break;
    case HUD_INTRO_BANNER: {
        const int16_t start = m_Hud.story ? 56 : 64;
        if (view->frame >= 24 && view->frame < start) {
            Draw_Pattern(patterns, 12 + m_Hud.number, 208, 84);
            Draw_Pattern(patterns, 12 + m_Hud.number, 544, 84);
        } else if (view->frame == start) {
            view->left = 96;
            view->image = 8;
        }
        for (uint8_t side = 0; side < 2; side++) {
            for (uint8_t part = 0; part < 4; part++) {
                Draw_Pattern(
                    patterns, view->image + part,
                    view->left + side * 320 + part * 32, 84);
            }
        }
        break;
    }
    case HUD_INTRO_MOVE_STARS:
        for (size_t i = 0; i < 128; i++) {
            const HUD_PARTICLE *const particle = &view->particles[i];
            if (particle->active != 0) {
                const int32_t x = (uint16_t)particle->center.x >> 4;
                const int32_t y = (uint16_t)particle->center.y >> 5;
                Draw_Pixel(x, y, 15);
                Draw_Pixel(x + 1, y, 15);
            }
        }
        break;
    case HUD_INTRO_CREATE_STARS:
    case HUD_INTRO_FINISH:
        break;
    }
}

void Hud_DrawLevels(const TEXT_GLYPH gaiji[256])
{
    for (uint8_t p = 0; p < 2; p++) {
        M_Level(gaiji, p);
    }
}

void Hud_DrawWarnings(const SPRITE_BANK *const portraits[2])
{
    for (uint8_t p = 0; p < 2; p++) {
        if (Gauge_TakeWarningPortrait(p)) {
            Draw_Portrait(portraits[p], 16 + p * 320, 16, true, false, p != 0);
            m_Warnings.players[p].phase = WARNING_PORTRAIT;
        }
    }
}

bool Hud_BeginWarningFlash(const TEXT_GLYPH gaiji[256])
{
    bool pending[2];
    for (uint8_t p = 0; p < 2; p++) {
        pending[p] = !Gauge_GetWarning(p).fresh
            && m_Warnings.players[p].phase == WARNING_PORTRAIT;
    }
    if (!pending[0] && !pending[1]) {
        return false;
    }
    Audio_ResetEffects();
    Audio_PlayEffect(19);
    Audio_UpdateEffects();
    Hud_DrawLevels(gaiji);
    for (uint8_t p = 0; p < 2; p++) {
        if (pending[p]) {
            m_Warnings.players[p].phase = WARNING_FADE;
            m_Warnings.players[p].frame = 0;
            M_WarningText(p, gaiji, TEXT_WHITE);
        }
    }
    m_Warnings.flash_frame = 0;
    return true;
}

bool Hud_UpdateWarningFlash(void)
{
    if (m_Warnings.flash_frame >= 27) {
        return false;
    }
    Palette_SetTone(100 + (m_Warnings.flash_frame & 1) * 50);
    m_Warnings.flash_frame++;
    return m_Warnings.flash_frame < 27;
}

void Hud_UpdateWarning(
    const uint8_t player, const TEXT_GLYPH gaiji[256],
    const GFX_COLOR palette[16])
{
    ASSERT(player < 2);
    WARNING *const warning = &m_Warnings.players[player];
    GAUGE_WARNING attack = Gauge_GetWarning(player);
    const uint8_t other = player ^ 1;
    if (!attack.fresh && warning->phase == WARNING_FADE) {
        if (warning->frame == 0) {
            warning->brightness = 0;
        }
        if (warning->frame < 30) {
            warning->brightness += warning->frame < 15 ? 13 : -13;
            warning->frame++;
            uint8_t attribute = TEXT_BLACK;
            if ((warning->frame & 1) == 0) {
                attribute = attack.attack == GAUGE_ATTACK_PELLET //
                    ? TEXT_CYAN
                    : attack.attack == GAUGE_ATTACK_BULLET //
                        ? TEXT_MAGENTA
                        : TEXT_RED;
                M_RestoreWarning(player, palette);
            } else {
                const uint8_t red = attack.attack == GAUGE_ATTACK_PELLET
                    ? g_Palette->colors[other][0]
                    : 120;
                const uint8_t blue = attack.attack == GAUGE_ATTACK_BOSS
                    ? g_Palette->colors[other][2]
                    : 120;
                Palette_SetColor(other, red, g_Palette->colors[other][1], blue);
            }
            M_WarningText(player, gaiji, attribute);
        } else {
            M_ClearWarning(player);
            M_RestoreWarning(player, palette);
            Gauge_ActivatePending(player);
            warning->phase = WARNING_IDLE;
            warning->brightness = 0;
            warning->fading_out = false;
        }
    }
    if (Gauge_GetWarning(player).active) {
        warning->brightness += warning->fading_out ? -4 : 4;
        if (!warning->fading_out && warning->brightness >= 144) {
            warning->fading_out = true;
        } else if (warning->fading_out && warning->brightness == 0) {
            warning->fading_out = false;
        }
        Palette_SetColor(
            other, warning->brightness, g_Palette->colors[other][1],
            g_Palette->colors[other][2]);
    }
}

void Hud_DrawDefeat(
    const BFNT *const patterns, const uint8_t loser,
    const uint16_t result_frame)
{
    ASSERT(
        patterns->width == 64 && patterns->height == 32
        && patterns->count == 4);
    const int16_t left = loser * 320 + 96;
    Draw_Pattern(patterns, 0, left, 40);
    Draw_Pattern(patterns, 1, left + 64, 40);
    const uint8_t frame = result_frame % 32;
    const int16_t top = frame < 16 ? frame + 32 : 64 - frame;
    const int16_t winner_left = (loser ^ 1) * 320 + 96;
    Draw_Pattern(patterns, 2, winner_left, top);
    Draw_Pattern(patterns, 3, winner_left + 64, top);
}

void Hud_BeginCover(void)
{
    m_Transition.phase = TRANSITION_COVER;
}

bool Hud_IsCovered(void)
{
    return m_Transition.midpoint;
}

void Hud_UpdateTransition(void)
{
    TRANSITION *const transition = &m_Transition;
    if (transition->phase == TRANSITION_NONE) {
        return;
    }
    const bool cover = transition->phase == TRANSITION_COVER;
    MATH16_VECTOR *const v = transition->vertices;
    if (transition->frame == 0) {
        v[0] =
            cover ? (MATH16_VECTOR) { 303, 382 } : (MATH16_VECTOR) { 303, 16 };
        v[1] =
            cover ? (MATH16_VECTOR) { 16, 382 } : (MATH16_VECTOR) { 303, 382 };
        v[2] = cover ? (MATH16_VECTOR) { 16, 16 } : (MATH16_VECTOR) { 16, 382 };
        v[3] = cover ? (MATH16_VECTOR) { 303, 16 } : (MATH16_VECTOR) { 16, 16 };
    }
    const CLIP clip = { cover ? 8 : 16, 0, 623, 191 };
    if (cover) {
        v[0].x -= 18;
        v[1].y -= 23;
        v[2].x += 18;
        v[3].y += 23;
        for (int16_t side = 0; side <= 320; side += 320) {
            const MATH16_VECTOR right[3] = { { side + 303, 8 },
                                             { side + 303, 191 },
                                             { side + v[0].x, v[0].y / 2 } };
            const MATH16_VECTOR left[3] = { { side + 16, 8 },
                                            { side + 16, 191 },
                                            { side + v[2].x, v[2].y / 2 } };
            Draw_StippledTriangle(&clip, right, 2, true);
            Draw_StippledTriangle(&clip, left, 2, true);
        }
        for (int16_t side = 0; side <= 320; side += 320) {
            const MATH16_VECTOR bottom[3] = { { side + 16, 191 },
                                              { side + 303, 191 },
                                              { side + v[1].x, v[1].y / 2 } };
            const MATH16_VECTOR top[3] = { { side + 16, 8 },
                                           { side + 303, 8 },
                                           { side + v[3].x, v[3].y / 2 } };
            Draw_StippledTriangle(&clip, bottom, 2, false);
            Draw_StippledTriangle(&clip, top, 2, false);
        }
    } else {
        v[0].y += 23;
        v[1].x -= 18;
        v[2].y -= 23;
        v[3].x += 18;
        for (int16_t side = 0; side <= 320; side += 320) {
            const MATH16_VECTOR bottom[3] = { { side + 16, 191 },
                                              { side + 303, 191 },
                                              { side + v[0].x, v[0].y / 2 } };
            const MATH16_VECTOR left[3] = { { side + 16, 8 },
                                            { side + 16, 191 },
                                            { side + v[1].x, v[1].y / 2 } };
            const MATH16_VECTOR top[3] = { { side + 16, 8 },
                                           { side + 303, 8 },
                                           { side + v[2].x, v[2].y / 2 } };
            const MATH16_VECTOR right[3] = { { side + 303, 8 },
                                             { side + 303, 191 },
                                             { side + v[3].x, v[3].y / 2 } };
            Draw_Triangle(&clip, bottom, 2);
            Draw_Triangle(&clip, left, 2);
            Draw_Triangle(&clip, top, 2);
            Draw_Triangle(&clip, right, 2);
        }
    }
    if (++transition->frame >= 16) {
        transition->frame = 0;
        if (cover) {
            Draw_BoxFill(&clip, 16, 8, 303, 191, 2);
            Draw_BoxFill(&clip, 336, 8, 623, 191, 2);
            transition->midpoint = true;
            transition->phase = TRANSITION_UNCOVER;
        } else {
            transition->phase = TRANSITION_NONE;
        }
    }
}
