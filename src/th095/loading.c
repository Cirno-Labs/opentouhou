#include "th095/loading.h"

#include "th095/anm.h"
#include "th095/ascii.h"

#include "core/base/utils.h"

#define M_TEXT_SLOT 0
#define M_SLOT 2
#define M_FADE_OUT 1

typedef enum {
    M_SCRIPT_PRAYER = 0,
    M_SCRIPT_NOW_LOADING = 1,
    M_SCRIPT_FLOWER = 2,
    M_SCRIPT_COUNT,
} M_SCRIPT;

static const VEC3 m_Pos = { 500.0f, 440.0f, 0.0f };

static ANM_ID m_Sprites[M_SCRIPT_COUNT];

RESULT Loading_Register(void)
{
    MUST(Anm_LoadCached(M_SLOT, "nowloading.anm"));
    // The original places each sprite after its script's first frame.
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        m_Sprites[i] = Anm_Spawn(M_SLOT, i);
        ANM_VM *const vm = Anm_Find(m_Sprites[i]);
        if (vm != nullptr) {
            vm->pos_offset = m_Pos;
        }
    }
    MUST(Anm_LoadCached(M_TEXT_SLOT, "text.anm"));
    return Ascii_Register();
}

void Loading_StopSprites(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Sprites); i++) {
        Anm_Interrupt(m_Sprites[i], M_FADE_OUT);
        m_Sprites[i] = 0;
    }
}
