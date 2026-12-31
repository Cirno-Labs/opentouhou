#include "th11/screen_effect.h"

#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/frame_timer.h"
#include "th11/game_time.h"
#include "th11/random.h"
#include "th11/render.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"

#include <limits.h>

#define M_CALC_PRIORITY 14

typedef enum {
    M_AREA_SCREEN,
    M_AREA_PLAY,
} M_AREA;

struct SCREEN_EFFECT {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    FRAME_TIMER timer;
    int32_t duration;
    int32_t alpha;
    uint32_t color;
    M_AREA area;
    bool sets_viewport;
    bool releasing;
    int32_t flashes;
    int32_t shake_from;
    int32_t shake_to;
    int32_t rise;
    int32_t hold;
    uint32_t fall;
};

static bool m_Frozen;
static bool m_GameExists;
static bool m_BlocksUpdates;
static bool m_BlocksShake;

static int32_t M_AddInt(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t M_Truncate(const double value)
{
    // Takes a double, as a float would round the value first. Returns
    // INT32_MIN out of range, where the game's results have it.
    if (!(value >= INT32_MIN && value < 2147483648.0)) {
        return INT32_MIN;
    }
    return (int32_t)value;
}

static RESULT M_Added(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    FrameTimer_Reset(&effect->timer);
    return OK;
}

static void M_Deleted(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    Chain_Remove(&effect->draw);
    Mem_Free(effect);
}

static void M_Auxiliary(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    Chain_Remove(&effect->calc);
}

static CHAIN_STATUS M_Fill(
    const SCREEN_EFFECT *const effect, const uint32_t color)
{
    if (effect->sets_viewport) {
        Render_SetViewport((VIEWPORT) { 0, 0, 640, 480, 0, 1 });
    }
    const VEC2 min =
        effect->area == M_AREA_PLAY ? (VEC2) { 32, 16 } : (VEC2) {};
    const VEC2 max =
        effect->area == M_AREA_PLAY ? (VEC2) { 416, 464 } : (VEC2) { 640, 480 };
    Anm_DrawSolidBox(
        min, max, (uint32_t)effect->alpha << 24 | color, Render_GetDraw());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const SCREEN_EFFECT *const effect = arg;
    return M_Fill(effect, effect->color);
}

static CHAIN_STATUS M_FadeIn(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_AUXILIARY;
    }
    if (effect->duration != 0) {
        effect->alpha = M_Truncate(
            255.0 - (double)effect->timer.elapsed * 255.0 / effect->duration);
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    }
    if (effect->timer.current >= effect->duration) {
        return CHAIN_AUXILIARY;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_FadeOut(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_AUXILIARY;
    }
    if (effect->duration != 0) {
        effect->alpha = effect->timer.current < effect->duration
            ? M_Truncate(
                  (double)effect->timer.elapsed * 255.0 / effect->duration)
            : 255;
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    }
    if (effect->timer.current >= M_AddInt(effect->duration, 2)) {
        return CHAIN_AUXILIARY;
    }
    if (!m_GameExists || !m_BlocksUpdates) {
        FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Flash(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_REMOVE;
    }
    const uint32_t alpha = effect->color >> 24;
    if (effect->timer.current < effect->duration) {
        const float faded =
            effect->timer.elapsed * (float)alpha / (float)effect->duration;
        effect->alpha = (int32_t)(alpha - (uint32_t)X87_Ftol(faded));
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    } else {
        effect->flashes = M_AddInt(effect->flashes, -1);
        effect->alpha = 0;
        if (effect->flashes <= 0) {
            return CHAIN_REMOVE;
        }
        FrameTimer_Set(&effect->timer, 0);
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawFlash(void *const arg)
{
    const SCREEN_EFFECT *const effect = arg;
    return M_Fill(effect, effect->color & 0xffffffu);
}

static CHAIN_STATUS M_Dim(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    if (!effect->releasing) {
        if (effect->duration != 0
            && effect->timer.current <= effect->duration) {
            effect->alpha = M_Truncate(
                (double)effect->timer.elapsed * 128.0 / effect->duration);
            FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
            return CHAIN_CONTINUE;
        }
    } else if (effect->timer.current <= 8) {
        effect->alpha = M_AddInt(
            128,
            (int32_t)(0u
                      - (uint32_t)M_Truncate(
                          (double)effect->timer.elapsed * 128.0 * 0.125)));
    } else {
        return CHAIN_AUXILIARY;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static float M_ShakeAxis(const float amplitude)
{
    switch (Random_U32() % 3) {
    case 1:
        return amplitude;
    case 2:
        return -amplitude;
    default:
        return 0.0f;
    }
}

static void M_ShakeCamera(const RENDER_STAGE stage, const float amplitude)
{
    RENDER_CAMERA camera = *Render_GetCamera(stage);
    camera.origin.x = M_ShakeAxis(amplitude);
    camera.origin.y = M_ShakeAxis(amplitude);
    Render_SetCamera(stage, &camera);
}

static CHAIN_STATUS M_Shake(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_AUXILIARY;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    if (effect->timer.current >= effect->duration) {
        return CHAIN_AUXILIARY;
    }
    const int32_t difference =
        (int32_t)((uint32_t)effect->shake_to - (uint32_t)effect->shake_from);
    float amplitude = (float)difference * effect->timer.elapsed;
    amplitude /= (float)effect->duration;
    amplitude += (float)effect->shake_from;
    M_ShakeCamera(RENDER_STAGE_BACKGROUND, amplitude);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_ShakeRamp(void *const arg)
{
    SCREEN_EFFECT *const effect = arg;
    if (m_Frozen) {
        return CHAIN_AUXILIARY;
    }
    if (!m_GameExists || m_BlocksUpdates || m_BlocksShake) {
        return CHAIN_CONTINUE;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    const int32_t current = effect->timer.current;
    const float elapsed = effect->timer.elapsed;
    const int32_t held_until = M_AddInt(effect->hold, effect->rise);
    const int32_t end = M_AddInt(held_until, (int32_t)effect->fall);
    float factor;
    if (current < effect->rise) {
        factor = elapsed / (float)effect->rise;
    } else if (current < held_until) {
        factor = 1.0f;
    } else if (current < end) {
        const float remaining =
            (float)((uint32_t)held_until + effect->fall) - elapsed;
        factor = remaining / (float)effect->fall;
    } else {
        return CHAIN_AUXILIARY;
    }
    M_ShakeCamera(RENDER_STAGE_PLAY_AREA, (float)effect->duration * factor);
    return CHAIN_CONTINUE;
}

static SCREEN_EFFECT *M_Start(
    CHAIN_STATUS (*const update)(void *), const int16_t priority,
    const SCREEN_EFFECT *const setup)
{
    SCREEN_EFFECT *const effect = Mem_Dup(setup, sizeof(*effect));
    Chain_InitElem(&effect->calc, update, effect);
    effect->calc.added = M_Added;
    effect->calc.deleted = M_Deleted;
    effect->calc.auxiliary = M_Auxiliary;
    Chain_InitElem(&effect->draw, M_Draw, effect);
    ASSERT(IS_OK(Chain_AddCalc(&effect->calc, M_CALC_PRIORITY)));
    if (priority >= 0) {
        ASSERT(IS_OK(Chain_AddDraw(&effect->draw, priority)));
    }
    return effect;
}

void ScreenEffect_FadeIn(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeIn, priority,
        &(SCREEN_EFFECT) {
            .duration = duration,
            .color = color,
            .sets_viewport = true,
        });
}

void ScreenEffect_FadeInPlayArea(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeIn, priority,
        &(SCREEN_EFFECT) {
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
        &(SCREEN_EFFECT) {
            .duration = duration,
            .color = color,
            .sets_viewport = true,
        });
}

void ScreenEffect_FadeOutPlayArea(
    const int16_t priority, const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeOut, priority,
        &(SCREEN_EFFECT) {
            .duration = duration,
            .color = color,
            .area = M_AREA_PLAY,
        });
}

void ScreenEffect_Flash(
    const int16_t priority, const int32_t duration, const int32_t count,
    const uint32_t color)
{
    SCREEN_EFFECT *const effect = M_Start(
        M_Flash, priority,
        &(SCREEN_EFFECT) {
            .duration = duration,
            .color = color,
            .flashes = count,
            .area = M_AREA_PLAY,
        });
    effect->draw.callback = M_DrawFlash;
}

SCREEN_EFFECT *ScreenEffect_Dim(const int16_t priority, const int32_t duration)
{
    return M_Start(M_Dim, priority, &(SCREEN_EFFECT) { .duration = duration });
}

SCREEN_EFFECT *ScreenEffect_DimPlayArea(
    const int16_t priority, const int32_t duration)
{
    return M_Start(
        M_Dim, priority,
        &(SCREEN_EFFECT) {
            .duration = duration,
            .area = M_AREA_PLAY,
        });
}

void ScreenEffect_EndDim(SCREEN_EFFECT *const effect)
{
    if (effect != nullptr) {
        effect->releasing = true;
        FrameTimer_Reset(&effect->timer);
    }
}

void ScreenEffect_Destroy(SCREEN_EFFECT *const effect)
{
    if (effect != nullptr) {
        Chain_Remove(&effect->calc);
    }
}

void ScreenEffect_Shake(
    const int32_t duration, const int32_t from, const int32_t to)
{
    M_Start(
        M_Shake, -1,
        &(SCREEN_EFFECT) {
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
        &(SCREEN_EFFECT) {
            .duration = amplitude,
            .rise = rise,
            .hold = hold,
            .fall = (uint32_t)fall,
        });
}

void ScreenEffect_Freeze(const bool frozen)
{
    m_Frozen = frozen;
}

void ScreenEffect_SetGameState(
    const bool exists, const bool blocks_updates, const bool blocks_shake)
{
    m_GameExists = exists;
    m_BlocksUpdates = blocks_updates;
    m_BlocksShake = blocks_shake;
}
