#include "th10/loading.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/progress.h"
#include "th10/sound.h"

#include "core/base/log.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 2
#define M_TEXT_SLOT 0
#define M_SIG_SLOT 1
#define M_SIG_LAYER 15
#define M_FRONT_SLOT 6
#define M_BULLET_SLOT 7
#define M_ASCII_SCRIPT 6

static const VEC3 m_AsciiPos = { 480.0f, 392.0f, 0.0f };

typedef struct {
    ANM_ID sig;
    // Each counts 1 once its file loaded, and 2 once the draw started its
    // sprite.
    int32_t sig_state;
    int32_t ascii_state;
    int32_t frames;
    bool done;
} M_LOADING;

static M_LOADING m_Loading;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static CHAIN_STATUS M_Calc(void *const arg)
{
    M_LOADING *const loading = arg;
    if (!loading->done) {
        Ascii_Activate();
        loading->done = true;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_LOADING *const loading = arg;
    if (loading->sig_state == 1) {
        loading->sig =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SIG_SLOT, 0, M_SIG_LAYER);
        loading->sig_state++;
    }
    if (loading->ascii_state == 1) {
        Ascii_StartLoadingSprite(M_ASCII_SCRIPT, m_AsciiPos);
        loading->ascii_state++;
    }
    loading->frames++;
    return CHAIN_CONTINUE;
}

RESULT Loading_Register(void)
{
    M_LOADING *const loading = &m_Loading;
    memset(loading, 0, sizeof(*loading));
    Chain_InitElem(&m_CalcElem, M_Calc, loading);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, loading);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    MUST(Anm_LoadCached(M_SIG_SLOT, "sig.anm"));
    loading->sig_state = 1;
    MUST(Ascii_Register());
    loading->ascii_state = 1;
    MUST(Anm_LoadCached(M_TEXT_SLOT, "text.anm"));
    Result_Log(Sound_Init(), LOG_LEVEL_WARNING);
    MUST(Anm_LoadCached(M_FRONT_SLOT, "front.anm"));
    MUST(Anm_LoadCached(M_BULLET_SLOT, "bullet.anm"));
    Progress_Load();
    return OK;
}

bool Loading_IsDone(void)
{
    return m_Loading.done;
}

int32_t Loading_GetFrames(void)
{
    return m_Loading.frames;
}
