#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "th05/assets/loaders/music_room.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/scenes/music_room.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MUSIC_ROOM_ASSETS assets;
} FIXTURE;

static char m_RoomSongs[8][8];
static size_t m_RoomSongCount;
static MUSIC_ID m_Songs[8];
static size_t m_SongCount;
static int16_t m_Fades[16];
static size_t m_FadeCount;
static unsigned m_Starts;
static unsigned m_NoteReads;
static bool m_Begun;

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK(m_SongCount < ARRAY_SIZE(m_Songs));
    m_Songs[m_SongCount++] = song;
}

void Audio_LoadMusicRoomSong(const char *const name)
{
    CHECK(m_RoomSongCount < ARRAY_SIZE(m_RoomSongs));
    CHECK(strlen(name) < sizeof(m_RoomSongs[0]));
    strcpy(m_RoomSongs[m_RoomSongCount++], name);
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

void Audio_GetPartNotes(uint8_t out[AUDIO_NOTE_PARTS])
{
    m_NoteReads++;
    memset(out, 0xff, AUDIO_NOTE_PARTS);
}

static void M_Init(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    m_RoomSongCount = m_SongCount = m_FadeCount = 0;
    m_Starts = m_NoteReads = 0;
    m_Begun = false;
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Palette_Bind(Video_SetDac);
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    f->assets.background.width = VIDEO_WIDTH;
    f->assets.background.height = VIDEO_HEIGHT;
    f->assets.background.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(f->assets.background.pixels, 14, VIDEO_VISIBLE_SIZE);
    for (size_t game = 0; game < MUSIC_ROOM_GAMES; game++) {
        f->assets.track_counts[game] = 14;
    }
    Wait_BeginApplication();
    Wait_BeginProgram();
    MusicRoom_BeginProcess();
    fake_Assets.music = f->assets;
}

// Runs one step of the scene with sample: its begin, which runs its first
// update, then updates. Returns whether it closed; fails when it shut the
// program down.
static bool M_Update(const INPUT_SAMPLE *const sample)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(sample);
    if (m_Begun) {
        g_SceneMusicRoom.update();
    } else {
        m_Begun = true;
        CHECK(Result_Ignore(g_SceneMusicRoom.begin(SCENE_TITLE)));
    }
    CHECK(fake_Scene.notifies == 0 || fake_Scene.event == SCENE_EVENT_DONE);
    return fake_Scene.notifies > 0;
}

// Steps once, then once after each of edges VSyncs, all with sample.
static bool M_Step(const unsigned edges, const INPUT_SAMPLE sample)
{
    bool complete = M_Update(&sample);
    for (unsigned i = 0; i < edges && !complete; i++) {
        Wait_VSync();
        complete = M_Update(&sample);
    }
    return complete;
}

static void M_End(FIXTURE *const f)
{
    g_SceneMusicRoom.end(SCENE_TITLE);
    MusicRoom_EndProcess();
    Mem_Free(f->assets.background.pixels);
    Text_ShutdownRam();
    Video_Shutdown();
}

TEST(first_flip_uses_84_rng_draws_and_preserves_motion_on_revisit)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(0, (INPUT_SAMPLE) {});
    uint32_t expected = 1;
    for (unsigned i = 0; i < 84; i++) {
        expected = expected * UINT32_C(0x015a4e35) + 1;
    }
    CHECK_EQ_INT(g_Random->seed, expected);
    CHECK_EQ_INT(m_NoteReads, 1);
    // The flip shows its page only after its frame.
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Wait_VSync();
    M_Update(&(INPUT_SAMPLE) {});
    CHECK_EQ_INT(g_Video->visible_page, 1);
    for (size_t x = 0; x < VIDEO_WIDTH; x++) {
        const size_t i = (VIDEO_HEIGHT - 1) * VIDEO_WIDTH + x;
        CHECK_EQ_INT(g_Video->pages[1][i] & 14, 14);
    }
    g_SceneMusicRoom.end(SCENE_TITLE);
    m_Begun = false;
    M_Step(0, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(g_Random->seed, expected);
    M_End(&f);
}

TEST(down_and_play_fade_out_and_load_the_next_track_of_th05)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(40, (INPUT_SAMPLE) {});
    M_Step(1, (INPUT_SAMPLE) { .down = true });
    M_Step(1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_FadeCount, 0);
    M_Step(1, (INPUT_SAMPLE) { .ok = true });
    M_Step(60, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_FadeCount, 1);
    CHECK_EQ_INT(m_Fades[0], 32);
    CHECK_EQ_INT(m_RoomSongCount, 1);
    CHECK_EQ_STR(m_RoomSongs[0], "st00");
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(m_SongCount, 0);
    M_End(&f);
}

TEST(left_and_right_switch_games_and_play_their_first_track)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(40, (INPUT_SAMPLE) {});
    M_Step(1, (INPUT_SAMPLE) { .right = true });
    M_Step(60, (INPUT_SAMPLE) {});
    M_Step(1, (INPUT_SAMPLE) { .left = true });
    M_Step(60, (INPUT_SAMPLE) {});
    M_Step(1, (INPUT_SAMPLE) { .left = true });
    M_Step(60, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_RoomSongCount, 3);
    CHECK_EQ_STR(m_RoomSongs[0], "r_00");
    CHECK_EQ_STR(m_RoomSongs[1], "op");
    CHECK_EQ_INT(m_Fades[0], 32);
    CHECK_EQ_INT(m_Fades[2], 32);
    M_End(&f);
}

TEST(up_wraps_to_quit_and_exit_waits_for_release)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(40, (INPUT_SAMPLE) {});
    M_Step(1, (INPUT_SAMPLE) { .up = true });
    M_Step(1, (INPUT_SAMPLE) {});
    CHECK(!M_Step(30, (INPUT_SAMPLE) { .ok = true }));
    CHECK_EQ_INT(m_RoomSongCount, 0);
    CHECK_EQ_INT(m_FadeCount, 0);
    unsigned frames = 0;
    while (!M_Step(1, (INPUT_SAMPLE) {})) {
        CHECK(++frames < 64);
    }
    CHECK_EQ_INT(m_FadeCount, 1);
    CHECK_EQ_INT(m_Fades[0], 16);
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Songs[0], MUSIC_OP);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_End(&f);
}

TEST(cancel_leaves_and_every_flip_reads_the_notes)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(40, (INPUT_SAMPLE) {});
    const unsigned reads = m_NoteReads;
    M_Step(10, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_NoteReads, reads + 10);
    M_Step(1, (INPUT_SAMPLE) { .cancel = true });
    unsigned frames = 0;
    while (!M_Step(1, (INPUT_SAMPLE) {})) {
        CHECK(++frames < 64);
    }
    CHECK_EQ_INT(m_RoomSongCount, 0);
    CHECK_EQ_INT(m_Songs[0], MUSIC_OP);
    M_End(&f);
}
