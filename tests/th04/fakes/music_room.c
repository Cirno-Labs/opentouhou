#include "tests/th04/fakes/music_room.h"

#include "tests/test.h"
#include "tests/th04/fakes/font_assets.h"
#include "th04/assets/loaders/music_room.h"
#include "th04/input.h"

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
    CHECK(!m_Active);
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

static void M_MusicRoomBegin(const MUSIC_ROOM_ASSETS *assets)
{
    CHECK(!m_Active);
    CHECK(FakeFontAssets_IsLoaded());
    CHECK(m_Process);
    m_Active = true;
}

static RESULT M_MusicRoomUpdate(
    const INPUT_SAMPLE *const sample, bool *const complete)
{
    CHECK(m_Active);
    Input_KeepSample(sample);
    FAIL_IF(m_FailUpdate, "Synthetic music_room update failure");
    *complete = m_Complete;
    return OK;
}

static void M_MusicRoomEnd(void)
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
    const RESULT result = M_MusicRoomUpdate(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_MusicRoomBegin(nullptr);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_MusicRoomEnd();
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
