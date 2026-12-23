#include "th10/screen_effect.h"

#include "th10/anm.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/render.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#define M_CALC_PRIORITY 14
#define M_DIM_ALPHA 128.0f
#define M_LOADING_FADE_PRIORITY 0x2b
#define M_LOADING_FADE_CALCS 32

typedef enum {
    M_AREA_SCREEN,
    M_AREA_PLAY,
} M_AREA;

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    FRAME_TIMER timer;
    int32_t duration; // or the amplitude of a ramped shake
    int32_t alpha;
    uint32_t color;
    M_AREA area;
    int32_t flashes; // left to run
    int32_t shake_from;
    int32_t shake_to;
    int32_t rise;
    int32_t hold;
    int32_t fall;
} M_EFFECT;

static bool m_Frozen;

static RESULT M_Added(void *const arg)
{
    M_EFFECT *const effect = arg;
    FrameTimer_Reset(&effect->timer);
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_EFFECT *const effect = arg;
    Chain_Remove(&effect->draw);
    Mem_Free(effect);
}

// Fills the effect's area with color, its alpha bits or'd with the
// effect's alpha.
static void M_Fill(const M_EFFECT *const effect, const uint32_t color)
{
    const GFX_RECT rect = effect->area == M_AREA_PLAY
        ? (GFX_RECT) { 32, 16, 384, 448 }
        : (GFX_RECT) { 0, 0, 640, 480 };
    Anm_DrawRect(rect, (uint32_t)effect->alpha << 24 | color);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const M_EFFECT *const effect = arg;
    M_Fill(effect, effect->color);
    return CHAIN_CONTINUE;
}

// Draws a flash, whose color holds its start alpha, without that alpha.
static CHAIN_STATUS M_DrawFlash(void *const arg)
{
    const M_EFFECT *const effect = arg;
    M_Fill(effect, effect->color & 0xffffff);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_FadeIn(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_REMOVE;
    }
    if (effect->duration != 0) {
        const float faded =
            effect->timer.elapsed * 255.0f / (float)effect->duration;
        effect->alpha = X87_Ftol(255.0f - faded);
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    }
    if (effect->timer.current >= effect->duration) {
        return CHAIN_REMOVE;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_FadeOut(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_REMOVE;
    }
    if (effect->duration != 0) {
        if (effect->timer.current < effect->duration) {
            effect->alpha = X87_Ftol(
                effect->timer.elapsed * 255.0f / (float)effect->duration);
        } else {
            effect->alpha = 255;
        }
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    }
    if (effect->timer.current >= effect->duration + 2) {
        return CHAIN_REMOVE;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Flash(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_REMOVE;
    }
    const int32_t start = (int32_t)(effect->color >> 24);
    if (effect->timer.current < effect->duration) {
        const float faded =
            (float)start * effect->timer.elapsed / (float)effect->duration;
        effect->alpha = start - X87_Ftol(faded);
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    } else {
        effect->alpha = 0;
        if (--effect->flashes <= 0) {
            return CHAIN_REMOVE;
        }
        FrameTimer_Set(&effect->timer, 0);
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Dim(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (effect->duration != 0 && effect->timer.current <= effect->duration) {
        effect->alpha = X87_Ftol(
            effect->timer.elapsed * M_DIM_ALPHA / (float)effect->duration);
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

// Returns amount, -amount or 0, as pick modulo 3 says.
static float M_ShakeAxis(const float amount, const uint32_t pick)
{
    switch (pick % 3) {
    case 1:
        return amount;
    case 2:
        return -amount;
    default:
        return 0.0f;
    }
}

// Returns the pick of the linear shake: two values of the effect RNG, the
// second in both halves.
static uint32_t M_LinearPick(void)
{
    Anm_EffectRandomU16();
    const uint32_t value = Anm_EffectRandomU16();
    return value << 16 | value;
}

static CHAIN_STATUS M_Shake(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_REMOVE;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    if (effect->timer.current >= effect->duration) {
        return CHAIN_REMOVE;
    }
    const int32_t from = effect->shake_from;
    const float scaled =
        (float)(effect->shake_to - from) * effect->timer.elapsed;
    const float amount = scaled / (float)effect->duration + (float)from;
    const float x = M_ShakeAxis(amount, M_LinearPick());
    const float y = M_ShakeAxis(amount, M_LinearPick());
    Render_SetShake((VEC2) { x, y });
    return CHAIN_CONTINUE;
}

// Tells whether a game runs and is not paused. th10 has no game scene, so
// none ever runs.
static bool M_GameRuns(void)
{
    return false;
}

static CHAIN_STATUS M_ShakeRamp(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_REMOVE;
    }
    if (!M_GameRuns()) {
        return CHAIN_CONTINUE;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    const int32_t current = effect->timer.current;
    const float elapsed = effect->timer.elapsed;
    const int32_t rise = effect->rise;
    const int32_t hold = effect->hold;
    const int32_t fall = effect->fall;
    float ratio = 1.0f;
    if (current < rise) {
        ratio = elapsed / (float)rise;
    } else if (current < rise + hold) {
        ratio = 1.0f;
    } else if (current < rise + hold + fall) {
        ratio = ((float)(uint32_t)(fall + hold + rise) - elapsed)
            / (float)(uint32_t)fall;
    } else {
        return CHAIN_REMOVE;
    }
    const float amount = (float)effect->duration * ratio;
    const float x = M_ShakeAxis(amount, Anm_EffectRandomU32InRange(3));
    const float y = M_ShakeAxis(amount, Anm_EffectRandomU32InRange(3));
    Render_SetShake((VEC2) { x, y });
    return CHAIN_CONTINUE;
}

// Starts an effect that runs update and, unless draw_priority is negative,
// draw.
static void M_StartDrawn(
    CHAIN_STATUS (*const update)(void *), CHAIN_STATUS (*const draw)(void *),
    const int16_t draw_priority, const M_EFFECT *const setup)
{
    // Unbounded, as the original's.
    M_EFFECT *const effect = Mem_Dup(setup, sizeof(*setup));
    Chain_InitElem(&effect->calc, update, effect);
    effect->calc.added = M_Added;
    effect->calc.deleted = M_Deleted;
    Chain_InitElem(&effect->draw, draw, effect);
    ASSERT(IS_OK(Chain_AddCalc(&effect->calc, M_CALC_PRIORITY)));
    if (draw_priority >= 0) {
        ASSERT(IS_OK(Chain_AddDraw(&effect->draw, draw_priority)));
    }
}

static void M_Start(
    CHAIN_STATUS (*const update)(void *), const int16_t draw_priority,
    const M_EFFECT *const setup)
{
    M_StartDrawn(update, M_Draw, draw_priority, setup);
}

void ScreenEffect_FadeIn(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeIn, priority,
        &(M_EFFECT) { .duration = duration, .color = color });
}

void ScreenEffect_FadeInPlayArea(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeIn, priority,
        &(M_EFFECT) {
            .duration = duration,
            .color = color,
            .alpha = 255,
            .area = M_AREA_PLAY,
        });
}

void ScreenEffect_FadeOut(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeOut, priority,
        &(M_EFFECT) { .duration = duration, .color = color });
}

void ScreenEffect_StartLoadingFade(void)
{
    ScreenEffect_FadeOut(M_LOADING_FADE_PRIORITY, M_LOADING_FADE_CALCS, 0);
}

void ScreenEffect_FadeOutPlayArea(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeOut, priority,
        &(M_EFFECT) {
            .duration = duration,
            .color = color,
            .area = M_AREA_PLAY,
        });
}

void ScreenEffect_Flash(
    const int16_t priority, const int32_t duration, const int32_t count,
    const uint32_t color)
{
    M_StartDrawn(
        M_Flash, M_DrawFlash, priority,
        &(M_EFFECT) {
            .duration = duration,
            .flashes = count,
            .color = color,
            .area = M_AREA_PLAY,
        });
}

void ScreenEffect_Dim(const int16_t priority, const int32_t duration)
{
    M_Start(M_Dim, priority, &(M_EFFECT) { .duration = duration });
}

void ScreenEffect_DimPlayArea(const int16_t priority, const int32_t duration)
{
    M_Start(
        M_Dim, priority,
        &(M_EFFECT) { .duration = duration, .area = M_AREA_PLAY });
}

void ScreenEffect_Shake(
    const int32_t duration, const int32_t from, const int32_t to)
{
    M_Start(
        M_Shake, -1,
        &(M_EFFECT) {
            .duration = duration,
            .shake_from = from,
            .shake_to = to,
        });
}

void ScreenEffect_ShakeRamp(
    const int32_t amplitude, const int32_t rise, const int32_t hold,
    const int32_t fall)
{
    M_Start(
        M_ShakeRamp, -1,
        &(M_EFFECT) {
            .duration = amplitude,
            .rise = rise,
            .hold = hold,
            .fall = fall,
        });
}

void ScreenEffect_Freeze(const bool frozen)
{
    m_Frozen = frozen;
}
