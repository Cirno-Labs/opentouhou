#include "tests/th04/fakes/high_scores.h"

#include "tests/test.h"
#include "tests/th04/fakes/font_assets.h"
#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/high_scores.h"
#include "th04/input.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

static bool m_Active;
static bool m_Complete;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeHighScores_Reset(void)
{
    CHECK(!m_Active);
    m_Complete = m_FailLoad = m_FailUpdate = false;
}

void FakeHighScores_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeHighScores_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeHighScores_Complete(void)
{
    m_Complete = true;
}

bool FakeHighScores_IsActive(void)
{
    return m_Active;
}

RESULT HighScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, HIGH_SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic high scores load failure");
    return OK;
}

static void M_HighScoresBegin(
    const HIGH_SCORES_ASSETS *assets, const PI_IMAGE *menu_background,
    const TEXT_GLYPH gaiji[256], const BFNT *numerals, const BFNT *labels,
    uint8_t configured_rank)
{
    CHECK(!m_Active);
    CHECK(FakeFontAssets_IsLoaded());
    m_Active = true;
}

static RESULT M_HighScoresUpdate(
    const INPUT_SAMPLE *const sample, bool *const complete)
{
    CHECK(m_Active);
    Input_KeepSample(sample);
    FAIL_IF(m_FailUpdate, "Synthetic high scores update failure");
    *complete = m_Complete;
    return OK;
}

static void M_HighScoresEnd(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(FakeFontAssets_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and closes on completion, as the real one.
static void M_SceneUpdate(void)
{
    bool complete = false;
    if (!Result_Log(
            M_HighScoresUpdate(g_InputSample, &complete), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_HighScoresBegin(nullptr, nullptr, nullptr, nullptr, nullptr, 0);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_HighScoresEnd();
}

const SCENE_STRATEGY g_SceneHighScores = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
