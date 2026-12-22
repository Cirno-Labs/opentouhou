#include "th08/loading.h"

#include "th08/anm.h"

#include "stg/chain.h"

#include <string.h>

#define M_SLOT 2
#define M_FIRST_SCRIPT 0x7c0
#define M_SPRITE_COUNT 3
#define M_DRAW_PRIORITY 2

typedef struct {
    ANM_VM sprites[M_SPRITE_COUNT];
    bool running[M_SPRITE_COUNT];
    bool shown; // started and not stopped yet
    bool stopping; // Loading_Stop came; the next Loading_Step sends it
    // A load's calcs ran but the one that sees the scene loaded, which
    // waits for the stop that ends the load.
    bool load_ending;
} M_LOADING;

static M_LOADING m_Loading;
static CHAIN_ELEM m_DrawElem;

static void M_StepSprites(M_LOADING *const loading)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        if (loading->running[i] && Anm_Step(&loading->sprites[i])) {
            loading->running[i] = false;
        }
    }
}

static void M_DrawSprites(const M_LOADING *const loading)
{
    const ANM_DRAW draw = Anm_GetScreenDraw();
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        if (!loading->running[i]) {
            continue;
        }
        ANM_VM sprite = loading->sprites[i];
        sprite.pos = Vec3_Add(sprite.pos, sprite.pos_offset);
        Anm_Draw(&sprite, &draw);
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_DrawSprites(arg);
    return CHAIN_CONTINUE;
}

RESULT Loading_Register(void)
{
    memset(&m_Loading, 0, sizeof(m_Loading));
    MUST(Anm_Load(M_SLOT, "nowloading.anm", M_FIRST_SCRIPT));
    Chain_InitElem(&m_DrawElem, M_Draw, &m_Loading);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Loading_Start(const VEC3 pos)
{
    M_LOADING *const loading = &m_Loading;
    if (loading->shown) {
        return;
    }
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        ANM_VM *const sprite = &loading->sprites[i];
        Anm_StartScriptAtOrigin(sprite, M_FIRST_SCRIPT + i);
        sprite->pos = pos;
        loading->running[i] = true;
    }
    loading->shown = true;
    loading->stopping = false;
}

// Steps the sprites as a calc, sending them a stop that came.
static void M_StepCalc(M_LOADING *const loading)
{
    if (loading->stopping) {
        for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
            loading->sprites[i].pending_interrupt = 1;
        }
        loading->stopping = false;
    }
    M_StepSprites(loading);
}

// Runs the calc that sees a load's scene loaded, if it waits.
static void M_EndLoad(M_LOADING *const loading)
{
    if (loading->load_ending) {
        loading->load_ending = false;
        M_StepCalc(loading);
    }
}

void Loading_Stop(void)
{
    M_LOADING *const loading = &m_Loading;
    if (loading->shown) {
        loading->shown = false;
        loading->stopping = true;
        M_EndLoad(loading);
    }
}

void Loading_Step(void)
{
    M_LOADING *const loading = &m_Loading;
    M_EndLoad(loading);
    M_StepCalc(loading);
}

void Loading_RunLoadCalcs(const int32_t calcs)
{
    M_LOADING *const loading = &m_Loading;
    for (int32_t calc = 1; calc < calcs; calc++) {
        M_StepSprites(loading);
    }
    if (calcs > 0) {
        loading->load_ending = true;
        if (loading->stopping || !loading->shown) {
            M_EndLoad(loading);
        }
    }
}

void Loading_FinishLoad(void)
{
    if (m_Loading.stopping) {
        Loading_Step();
    }
}

void Loading_DrawOverCopy(void)
{
    M_DrawSprites(&m_Loading);
}
