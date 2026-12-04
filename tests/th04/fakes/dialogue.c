#include "tests/th04/fakes/dialogue.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/gameplay.h"

struct DIALOGUE_SCRIPT {
    CHARACTER character;
    STAGE stage;
};

struct DIALOGUE_DATA {
    DIALOGUE_SCRIPT scripts[CHARACTER_COUNT][8];
};

static DIALOGUE_DATA m_Data;
static INPUT_FRAME *m_Input;
static const DIALOGUE_SCRIPT *m_Script;
static unsigned m_Starts;
static bool m_Active;
static bool m_Showing;
static bool m_Complete;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeDialogue_Reset(void)
{
    CHECK(!m_Active);
    m_Input = nullptr;
    m_Script = nullptr;
    m_Starts = 0;
    m_Showing = m_Complete = m_FailLoad = m_FailUpdate = false;
}

void FakeDialogue_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeDialogue_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeDialogue_Complete(const INPUT_FRAME input)
{
    CHECK(m_Active && m_Showing);
    *m_Input = input;
    m_Complete = true;
}

bool FakeDialogue_IsActive(void)
{
    return m_Active;
}

bool FakeDialogue_IsShowing(void)
{
    return m_Showing;
}

unsigned FakeDialogue_GetStarts(void)
{
    return m_Starts;
}

STAGE FakeDialogue_GetStage(void)
{
    CHECK(m_Script != nullptr);
    return m_Script->stage;
}

CHARACTER FakeDialogue_GetCharacter(void)
{
    CHECK(m_Script != nullptr);
    return m_Script->character;
}

RESULT Dialogue_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Authored dialogue load failure");
    CHECK(FakeFonts_IsLoaded());
    memset(&m_Data, 0, sizeof(m_Data));
    out->data = &m_Data;
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
            DIALOGUE_SCRIPT *const script = &m_Data.scripts[character][stage];
            script->character = character;
            script->stage = stage;
            out->stage[character][stage] = script;
        }
        out->bad[character] = &m_Data.scripts[character][7];
        m_Data.scripts[character][7].character = character;
        m_Data.scripts[character][7].stage = STAGE_FIVE;
    }
    return OK;
}

void Dialogue_Free(DIALOGUE_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(!m_Active);
    if (assets->data != nullptr) {
        CHECK(FakeFonts_IsLoaded());
    }
    memset(assets, 0, sizeof(*assets));
}

void Dialogue_Begin(
    const DIALOGUE_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *const input)
{
    CHECK(!m_Active && FakeGameplay_IsActive());
    CHECK(FakeFonts_IsLoaded());
    m_Input = input;
    m_Active = true;
}

void Dialogue_Start(const DIALOGUE_SCRIPT *const script)
{
    CHECK(m_Active && !m_Showing);
    m_Script = script;
    m_Starts++;
    m_Showing = true;
    m_Complete = false;
}

RESULT Dialogue_Update(const INPUT_SAMPLE *sample, bool *const complete)
{
    CHECK(m_Active && m_Showing);
    FAIL_IF(m_FailUpdate, "Authored dialogue update failure");
    *complete = m_Complete;
    if (*complete) {
        m_Showing = false;
    }
    return OK;
}

void Dialogue_End(void)
{
    CHECK(m_Active && FakeGameplay_IsActive());
    CHECK(FakeFonts_IsLoaded());
    m_Active = false;
    m_Showing = false;
}
