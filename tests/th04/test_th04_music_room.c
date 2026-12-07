#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "th04/assets/loaders/music_room.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/scenes/music_room.h"
#include "th04/wait.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

typedef struct {
    MUSIC_ROOM_ASSETS assets;
} FIXTURE;

static MUSIC_ID m_Songs[16];
static size_t m_SongCount;
static int16_t m_Fades[16];
static size_t m_FadeCount;
static bool m_FailSong;
static unsigned m_Starts;
static bool m_Begun;

RESULT Audio_LoadSong(const MUSIC_ID song)
{
    CHECK(m_SongCount < ARRAY_SIZE(m_Songs));
    m_Songs[m_SongCount++] = song;
    FAIL_IF(m_FailSong, "Injected music-room song failure");
    return OK;
}

void Audio_StartSong(void)
{
    m_Starts++;
}

void Audio_FadeSong(const int8_t speed)
{
    CHECK(m_FadeCount < ARRAY_SIZE(m_Fades));
    m_Fades[m_FadeCount++] = speed;
}

static void M_Prepare(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    m_SongCount = m_FadeCount = m_Starts = 0;
    m_FailSong = false;
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Palette_Init(Video_SetDac);
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    f->assets.background.width = VIDEO_WIDTH;
    f->assets.background.height = VIDEO_HEIGHT;
    f->assets.background.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(f->assets.background.pixels, 14, VIDEO_VISIBLE_SIZE);
    Wait_BeginApplication();
    Wait_BeginProgram();
    MusicRoom_BeginProcess();
}

static void M_Init(FIXTURE *const f)
{
    M_Prepare(f);
    fake_Assets.music = f->assets;
    m_Begun = false;
}

// Runs one step of the scene with sample: its begin, which runs its first
// update, then updates. Fails when it shut the program down; completes
// when it closed.
static RESULT M_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(sample);
    if (m_Begun) {
        g_SceneMusicRoom.update();
    } else {
        m_Begun = true;
        CHECK(Result_Ignore(g_SceneMusicRoom.begin(SCENE_OPENING)));
    }
    const bool notified = fake_Scene.notifies > 0;
    *complete = notified && fake_Scene.event == SCENE_EVENT_DONE;
    if (notified && fake_Scene.event == SCENE_EVENT_SHUTDOWN) {
        return FAIL("Music room scene shut down");
    }
    return OK;
}

static bool M_Step(
    FIXTURE *const f, const unsigned edges, const INPUT_SAMPLE sample)
{
    bool complete;
    CHECK(Result_Ignore(M_Update(&sample, &complete)));
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync();
        CHECK(Result_Ignore(M_Update(&sample, &complete)));
    }
    return complete;
}

static void M_Release(FIXTURE *const f)
{
    MusicRoom_EndProcess();
    Mem_Free(f->assets.background.pixels);
    Text_ShutdownRam();
    Video_Shutdown();
}

static void M_End(FIXTURE *const f)
{
    g_SceneMusicRoom.end(SCENE_OPENING);
    M_Release(f);
}

TEST(first_animation_uses_96_rng_draws_and_preserves_motion_on_revisit)
{
    FIXTURE f;
    M_Init(&f);
    const INPUT_SAMPLE sample = {};
    bool complete;
    CHECK(Result_Ignore(M_Update(&sample, &complete)));
    uint32_t expected = 1;
    for (unsigned i = 0; i < 96; i++) {
        expected = expected * UINT32_C(0x015a4e35) + 1;
    }
    CHECK_EQ_INT(g_Random->seed, expected);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[1][i] & 14, 14);
    }
    g_SceneMusicRoom.end(SCENE_OPENING);
    m_Begun = false;
    CHECK(Result_Ignore(M_Update(&sample, &complete)));
    CHECK_EQ_INT(g_Random->seed, expected);
    M_End(&f);
}

TEST(play_and_cancel_keep_the_control_sample_through_comment_animation)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .down = true });
    M_Step(&f, 5, (INPUT_SAMPLE) { .down = true });
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true, .cancel = true });
    CHECK_EQ_INT(m_FadeCount, 1);
    CHECK_EQ_INT(m_Fades[0], 32);
    CHECK_EQ_INT(m_SongCount, 0);
    M_Step(&f, 9, (INPUT_SAMPLE) { .up = true });
    CHECK_EQ_INT(m_SongCount, 0);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Songs[0], MUSIC_ST00);
    CHECK_EQ_INT(m_Fades[1], 16);
    CHECK(M_Step(&f, 18, (INPUT_SAMPLE) {}));
    CHECK_EQ_INT(m_Songs[1], MUSIC_OP);
    CHECK_EQ_INT(m_Starts, 2);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_End(&f);
}

TEST(up_wraps_to_quit_and_exit_waits_for_release)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .up = true });
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 5, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(m_SongCount, 0);
    CHECK_EQ_INT(m_FadeCount, 0);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_Fades[0], 16);
    CHECK(M_Step(&f, 18, (INPUT_SAMPLE) {}));
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Songs[0], MUSIC_OP);
    M_End(&f);
}

TEST(song_load_failure_stops_without_another_animation_or_request)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true });
    M_Step(&f, 9, (INPUT_SAMPLE) {});
    m_FailSong = true;
    Wait_VSync();
    const INPUT_SAMPLE sample = {};
    bool complete;
    CHECK(!Result_Ignore(M_Update(&sample, &complete)));
    const uint32_t seed = g_Random->seed;
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK(!Result_Ignore(M_Update(&sample, &complete)));
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(g_Random->seed, seed);
    M_End(&f);
}

static void M_SceneStep(const unsigned edges, const INPUT_SAMPLE sample)
{
    Input_Store(&sample);
    g_SceneMusicRoom.update();
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync();
        g_SceneMusicRoom.update();
    }
}

TEST(scene_runs_on_the_shared_latch_and_closes_after_quit)
{
    FIXTURE f;
    M_Init(&f);
    Input_Clear();
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE clear = {};
    Input_Store(&clear);
    CHECK(Result_Ignore(g_SceneMusicRoom.begin(SCENE_OPENING)));
    M_SceneStep(1, (INPUT_SAMPLE) {});
    M_SceneStep(1, (INPUT_SAMPLE) { .up = true });
    M_SceneStep(1, (INPUT_SAMPLE) {});
    M_SceneStep(5, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    CHECK(g_Input->actions & GAME_KEY_OK);
    Input_Store(&clear);
    for (unsigned i = 0; i < 64 && fake_Scene.notifies == 0; i++) {
        Wait_VSync();
        g_SceneMusicRoom.update();
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    g_SceneMusicRoom.end(SCENE_OPENING);
    M_Release(&f);
}
