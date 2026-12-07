#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/random.h"
#include "th04/scene_run.h"
#include "th04/scenes/music_room.h"

typedef struct {
    MUSIC_ROOM_ASSETS assets;
    WAIT_CLOCK clock;
    INPUT_FRAME input;
} FIXTURE;

static char m_Songs[16][16];
static size_t m_SongCount;
static int16_t m_Fades[16];
static size_t m_FadeCount;
static bool m_FailSong;
static unsigned m_Starts;

RESULT Audio_LoadSong(const char *const name)
{
    CHECK(m_SongCount < ARRAY_SIZE(m_Songs));
    CHECK(strlen(name) < sizeof(m_Songs[0]));
    strcpy(m_Songs[m_SongCount++], name);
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
    Palette_Init();
    Random_Reset();
    f->assets.background.width = VIDEO_WIDTH;
    f->assets.background.height = VIDEO_HEIGHT;
    f->assets.background.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(f->assets.background.pixels, 14, VIDEO_VISIBLE_SIZE);
    Wait_Init(&f->clock);
    Wait_Begin(&f->clock, 0);
    MusicRoom_BeginProcess();
}

static void M_Init(FIXTURE *const f)
{
    M_Prepare(f);
    MusicRoom_Begin(&f->assets, &f->clock, &f->input);
}

static bool M_Step(
    FIXTURE *const f, const unsigned edges, const INPUT_SAMPLE sample)
{
    bool complete;
    CHECK(Result_Ignore(MusicRoom_Update(&sample, &complete)));
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync(&f->clock);
        CHECK(Result_Ignore(MusicRoom_Update(&sample, &complete)));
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
    MusicRoom_End();
    M_Release(f);
}

TEST(first_animation_uses_96_rng_draws_and_preserves_motion_on_revisit)
{
    FIXTURE f;
    M_Init(&f);
    const INPUT_SAMPLE sample = {};
    bool complete;
    CHECK(Result_Ignore(MusicRoom_Update(&sample, &complete)));
    uint32_t expected = 1;
    for (unsigned i = 0; i < 96; i++) {
        expected = expected * UINT32_C(0x015a4e35) + 1;
    }
    CHECK_EQ_INT(g_Random->seed, expected);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[1][i] & 14, 14);
    }
    MusicRoom_End();
    MusicRoom_Begin(&f.assets, &f.clock, &f.input);
    CHECK(Result_Ignore(MusicRoom_Update(&sample, &complete)));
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
    CHECK_EQ_STR(m_Songs[0], "st00");
    CHECK_EQ_INT(m_Fades[1], 16);
    CHECK(M_Step(&f, 18, (INPUT_SAMPLE) {}));
    CHECK_EQ_STR(m_Songs[1], "op");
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
    CHECK_EQ_STR(m_Songs[0], "op");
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
    Wait_VSync(&f.clock);
    const INPUT_SAMPLE sample = {};
    bool complete;
    CHECK(!Result_Ignore(MusicRoom_Update(&sample, &complete)));
    const uint32_t seed = g_Random->seed;
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK(!Result_Ignore(MusicRoom_Update(&sample, &complete)));
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(g_Random->seed, seed);
    M_End(&f);
}

static void M_SceneStep(const unsigned edges, const INPUT_SAMPLE sample)
{
    g_SceneRun.sample = &sample;
    g_SceneMusicRoom.update();
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync(&g_SceneRun.clock);
        g_SceneMusicRoom.update();
    }
    g_SceneRun.sample = nullptr;
}

TEST(scene_runs_on_the_shared_latch_and_closes_after_quit)
{
    FIXTURE f;
    M_Prepare(&f);
    memset(&g_SceneRun, 0, sizeof(g_SceneRun));
    g_SceneRun.clock = f.clock;
    fake_Assets.music = f.assets;
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE clear = {};
    g_SceneRun.sample = &clear;
    CHECK(Result_Ignore(g_SceneMusicRoom.begin(SCENE_OPENING)));
    M_SceneStep(1, (INPUT_SAMPLE) {});
    M_SceneStep(1, (INPUT_SAMPLE) { .up = true });
    M_SceneStep(1, (INPUT_SAMPLE) {});
    M_SceneStep(5, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    CHECK(g_SceneRun.input.actions & GAME_KEY_OK);
    g_SceneRun.sample = &clear;
    for (unsigned i = 0; i < 64 && fake_Scene.notifies == 0; i++) {
        Wait_VSync(&g_SceneRun.clock);
        g_SceneMusicRoom.update();
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    CHECK(IS_OK(g_SceneRun.result));
    g_SceneRun.result = FAIL("Synthetic failure");
    Wait_VSync(&g_SceneRun.clock);
    g_SceneMusicRoom.update();
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    Result_Ignore(g_SceneRun.result);
    g_SceneRun.result = OK;
    g_SceneMusicRoom.end(SCENE_OPENING);
    M_Release(&f);
}
