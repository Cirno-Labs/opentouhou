#include "tests/th04/fakes/scores.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"

static INPUT_FRAME *m_Input;
static bool m_Active;
static bool m_Complete;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeScores_Reset(void)
{
    CHECK(!m_Active);
    m_Input = nullptr;
    m_Complete = m_FailLoad = m_FailUpdate = false;
}

void FakeScores_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeScores_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeScores_Complete(void)
{
    m_Complete = true;
}

bool FakeScores_IsActive(void)
{
    return m_Active;
}

RESULT ScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic scores load failure");
    return OK;
}

void Scores_Begin(
    const SCORES_ASSETS *assets, const PI_IMAGE *menu_background,
    const TEXT_GLYPH gaiji[256], const BFNT *numerals, const BFNT *labels,
    uint8_t configured_rank, WAIT_CLOCK *clock, INPUT_FRAME *const input)
{
    CHECK(!m_Active);
    CHECK(FakeFonts_IsLoaded());
    m_Input = input;
    m_Active = true;
}

RESULT Scores_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    CHECK(m_Active);
    Input_Reset(m_Input, sample);
    FAIL_IF(m_FailUpdate, "Synthetic scores update failure");
    *complete = m_Complete;
    return OK;
}

void Scores_End(void)
{
    CHECK(m_Active);
    CHECK(FakeFonts_IsLoaded());
    m_Active = false;
}
