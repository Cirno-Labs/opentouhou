#include "tests/th04/fakes/music_room.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "th04/input.h"
#include "th04/scene_run.h"

static bool m_Active;
static bool m_Complete;
static bool m_FailLoad;
static bool m_FailUpdate;

static bool m_Process;

void MusicRoom_BeginProcess(void)
{
    CHECK(!m_Process);
    m_Process = true;
}

void MusicRoom_EndProcess(void)
{
    CHECK(m_Process && !m_Active);
    m_Process = false;
}

void FakeMusicRoom_Reset(void)
{
    CHECK(!m_Active);
    m_Complete = m_FailLoad = m_FailUpdate = false;
}

void FakeMusicRoom_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeMusicRoom_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeMusicRoom_Complete(void)
{
    m_Complete = true;
}

bool FakeMusicRoom_IsActive(void)
{
    return m_Active;
}

RESULT MusicRoomAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic music_room load failure");
    return OK;
}

void MusicRoom_Begin(const MUSIC_ROOM_ASSETS *assets)
{
    CHECK(!m_Active);
    CHECK(FakeFonts_IsLoaded());
    CHECK(m_Process);
    m_Active = true;
}

RESULT MusicRoom_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    CHECK(m_Active);
    Input_Reset(sample);
    FAIL_IF(m_FailUpdate, "Synthetic music_room update failure");
    *complete = m_Complete;
    return OK;
}

void MusicRoom_End(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(FakeFonts_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and closes on completion, as the real one.
static void M_SceneUpdate(void)
{
    bool complete = false;
    const RESULT result = MusicRoom_Update(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    MusicRoom_Begin(nullptr);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    MusicRoom_End();
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
