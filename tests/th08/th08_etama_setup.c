#include "tests/th08/th08_etama_setup.h"

#include "tests/test.h"
#include "th08/anm.h"
#include "th08/effect_pool.h"

#include "core/base/log.h"
#include "core/base/result.h"
#include "core/base/utils.h"

#define I(x) { .i = (x) }
#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE_OP 3
#define M_END_OP -1
#define M_SPRITE_COUNT 0xc0
#define M_SCRIPT_COUNT 0x74
#define M_SPRITE(n) (EFFECT_FIRST_SCRIPT + (n))

static ANM_INSTR m_Long8[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE(0))),
    INSTR(M_END_OP, 1000),
};

static ANM_INSTR m_Long16[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE(16))),
    INSTR(M_END_OP, 1000),
};

static ANM_INSTR m_Long32[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE(32))),
    INSTR(M_END_OP, 1000),
};

static ANM_INSTR m_Long64[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE(48))),
    INSTR(M_END_OP, 1000),
};

static ANM_INSTR m_Spawn[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE(16))),
    INSTR(M_END_OP, 2),
};

static ANM_INSTR m_Fade[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE(16))),
    INSTR(M_END_OP, 4),
};

static const ANM_SCRIPT m_Scripts[] = {
    { m_Long8, 2, 0 },  { m_Long16, 2, 0 }, { m_Long32, 2, 0 },
    { m_Long64, 2, 0 }, { m_Spawn, 2, 0 },  { m_Fade, 2, 0 },
};

// Returns the index into m_Scripts of etama.anm's script.
static int32_t M_ScriptFor(const int32_t script)
{
    if (script == 0) {
        return 0;
    }
    if ((script >= 7 && script <= 9) || script == 109 || script == 110
        || (script >= 113 && script <= 115)) {
        return 2;
    }
    if (script == 25) {
        return 3;
    }
    if ((script >= 18 && script <= 24) || script == 27) {
        return 4;
    }
    if ((script >= 15 && script <= 17) || script == 26) {
        return 5;
    }
    return 1;
}

void EtamaSetup_Install(void)
{
    const RESULT texture = Anm_CreateTexture(0, 256, 256, ANM_TEXTURE_RGBA8);
    CHECK(Result_Log(texture, LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        const float high = i < 64 ? (float)(8 << (i / 16)) : 16.0f;
        const ANM_SPRITE sprite = {
            .slot = 6,
            .x1 = high,
            .y1 = high,
            .texture_width = 256.0f,
            .texture_height = 256.0f,
            .u1 = high / 256.0f,
            .v1 = high / 256.0f,
            .width = high,
            .height = high,
            .scale_x = 1.0f,
            .scale_y = 1.0f,
        };
        Anm_SetSpriteEntry(M_SPRITE(i), &sprite);
    }
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        Anm_SetScriptEntry(M_SPRITE(i), &m_Scripts[M_ScriptFor(i)]);
    }
}
