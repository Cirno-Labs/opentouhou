#include "th10/scenes/title.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/loading.h"
#include "th10/sound.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 6
#define M_SLOT 0x19
#define M_V_SLOT 0x1a
#define M_SIG_SLOT 1
#define M_LOADING_FRAMES 300
#define M_LAYER 15
#define M_LOGO_SCRIPT 88
#define M_PROMPT_SCRIPT 90
#define M_V_SCRIPT 0

// The ANM files whose sprites the title clears as it enters.
static const int32_t m_ClearedSlots[] = { 6, 7, 2, 3, 0 };

typedef enum {
    M_MODE_ENTER,
    M_MODE_OPENING,
} M_MODE;

typedef struct {
    bool created;
    bool started; // the calc element runs
    M_MODE mode;
    ANM_ID logo;
    ANM_ID prompt;
    ANM_ID background;
} M_TITLE;

static M_TITLE m_Title;
static CHAIN_ELEM m_CalcElem;

// Starts the opening's sprites, unless they run already.
static void M_EnterOpening(M_TITLE *const title)
{
    if (Anm_Find(title->logo) == nullptr) {
        title->logo =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, M_LOGO_SCRIPT, M_LAYER);
        title->prompt =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, M_PROMPT_SCRIPT, M_LAYER);
        title->background =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_V_SLOT, M_V_SCRIPT, M_LAYER);
    }
    title->mode = M_MODE_OPENING;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    M_TITLE *const title = arg;
    if (!title->started) {
        return CHAIN_CONTINUE;
    }
    if (title->mode == M_MODE_ENTER) {
        for (size_t i = 0; i < ARRAY_SIZE(m_ClearedSlots); i++) {
            Anm_RemoveFile(m_ClearedSlots[i]);
        }
        Ascii_StopLoadingSprite();
        Sound_PlayMusic("bgm/th10_02.wav");
        M_EnterOpening(title);
    }
    return CHAIN_CONTINUE;
}

RESULT Title_Create(void)
{
    M_TITLE *const title = &m_Title;
    memset(title, 0, sizeof(*title));
    Chain_InitElem(&m_CalcElem, M_Calc, title);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    MUST(Anm_LoadCached(M_SLOT, "title.anm"));
    MUST(Anm_LoadCached(M_V_SLOT, "title_v.anm"));
    title->created = true;
    return OK;
}

void Title_Poll(void)
{
    M_TITLE *const title = &m_Title;
    if (!title->created || title->started
        || Loading_GetFrames() < M_LOADING_FRAMES) {
        return;
    }
    // Also marks the loading screen's sprite of sig.anm for removal.
    Anm_Free(M_SIG_SLOT);
    title->started = true;
    Hook_Call(TITLE_EVENT_START, nullptr);
}
