#include "th095/screen_effect.h"

#include "th095/anm.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"
#include "th095/render.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"

#define M_CALC_PRIORITY 2

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    FRAME_TIMER timer;
    int32_t duration;
    int32_t alpha;
    uint32_t color;
    int32_t flashes; // left to run
    // A shake's.
    int32_t amplitude;
    int32_t rise;
    int32_t hold;
    int32_t fall;
} M_EFFECT;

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

static CHAIN_STATUS M_DrawFlash(void *const arg)
{
    const M_EFFECT *const effect = arg;
    const GFX_RECT play_area = { 128, 16, 384, 448 };
    const uint32_t color = effect->color & 0xffffff;
    Anm_DrawRect(play_area, (uint32_t)effect->alpha << 24 | color);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Flash(void *const arg)
{
    M_EFFECT *const effect = arg;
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

// Returns 0, amount or -amount, as a random number picks.
static float M_ShakeOffset(const float amount)
{
    switch (Random_U32InRange(3)) {
    case 1:
        return amount;
    case 2:
        return -amount;
    default:
        return 0.0f;
    }
}

static CHAIN_STATUS M_Shake(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (Anm_IsPhotoHeld()) {
        return CHAIN_CONTINUE;
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    const int32_t frame = effect->timer.current;
    const int32_t end = effect->rise + effect->hold + effect->fall;
    float amount = 1.0f;
    if (frame < effect->rise) {
        amount = effect->timer.elapsed / (float)effect->rise;
    } else if (frame < effect->rise + effect->hold) {
        amount = 1.0f;
    } else if (frame < end) {
        const double left =
            (double)(float)(uint32_t)end - effect->timer.elapsed;
        amount = (float)(left / (float)(uint32_t)effect->fall);
    } else {
        return CHAIN_REMOVE;
    }
    amount = (float)effect->amplitude * amount;
    VEC2 *const origin = &Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin;
    origin->x = M_ShakeOffset(amount);
    origin->y = M_ShakeOffset(amount);
    return CHAIN_CONTINUE;
}

void ScreenEffect_ShakeRamp(
    const int32_t amplitude, const int32_t rise, const int32_t hold,
    const int32_t fall)
{
    // Unbounded, as the original's.
    M_EFFECT *const effect = Mem_Alloc(sizeof(*effect));
    *effect = (M_EFFECT) {
        .amplitude = amplitude,
        .rise = rise,
        .hold = hold,
        .fall = fall,
    };
    Chain_InitElem(&effect->calc, M_Shake, effect);
    effect->calc.added = M_Added;
    effect->calc.deleted = M_Deleted;
    ASSERT(IS_OK(Chain_AddCalc(&effect->calc, M_CALC_PRIORITY)));
}

void ScreenEffect_Flash(
    const int16_t priority, const int32_t duration, const int32_t count,
    const uint32_t color)
{
    // Unbounded, as the original's.
    M_EFFECT *const effect = Mem_Alloc(sizeof(*effect));
    *effect = (M_EFFECT) {
        .duration = duration,
        .flashes = count,
        .color = color,
    };
    Chain_InitElem(&effect->calc, M_Flash, effect);
    effect->calc.added = M_Added;
    effect->calc.deleted = M_Deleted;
    Chain_InitElem(&effect->draw, M_DrawFlash, effect);
    ASSERT(IS_OK(Chain_AddCalc(&effect->calc, M_CALC_PRIORITY)));
    ASSERT(IS_OK(Chain_AddDraw(&effect->draw, priority)));
}
