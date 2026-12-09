#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/scenes/music_room.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
    TEXT_GLYPH marker;
} FIXTURE;

static const FAKE_AUDIO_KIND m_SongSteps[3] = {
    FAKE_AUDIO_STOP_SONG,
    FAKE_AUDIO_LOAD_SONG,
    FAKE_AUDIO_START_SONG,
};

// Checks that each song change runs stop, load, start; returns how many
// audio commands were sent.
static size_t M_Commands(void)
{
    for (size_t i = 0; i < fake_Audio.count; i++) {
        CHECK_EQ_INT(fake_Audio.calls[i].kind, m_SongSteps[i % 3]);
    }
    return fake_Audio.count;
}

// Returns the song loaded last.
static int16_t M_Song(void)
{
    const size_t loads = FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY);
    return FakeAudio_GetValue(FAKE_AUDIO_LOAD_SONG, loads - 1);
}

// What one update did: the event it notified, FAKE_SCENE_NO_EVENT for none, and
// whether it kept its input.
typedef struct {
    SCENE_EVENT next;
    bool sensed;
} STEP;

// Updates the scene with keys held.
static STEP M_Poll(const uint16_t keys)
{
    fake_Input = (INPUT_FRAME) { .players = { keys, 0 } };
    Fake_Reset();
    g_SceneMusicRoom.update();
    return (STEP) {
        .next = Fake_CallCount("Scene_Notify") > 0 //
            ? fake_Scene.event
            : FAKE_SCENE_NO_EVENT,
        .sensed = Fake_CallCount("Input_Keep") > 0,
    };
}

// Enters the room from the title, which updates it once with keys held.
static void M_Begin(const uint16_t keys)
{
    fake_Input = (INPUT_FRAME) { .players = { keys, 0 } };
    CHECK(Result_Ignore(g_SceneMusicRoom.begin(SCENE_TITLE)));
}

static void M_Init(FIXTURE *const fixture, const uint16_t keys)
{
    memset(fixture, 0, sizeof(*fixture));
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    FakeAudio_Reset();
    Arena_Create(&fixture->arena, "Music Room test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    fake_Assets.music_room.background.width = 640;
    fake_Assets.music_room.background.height = 400;
    fake_Assets.music_room.background.pixels =
        Allocator_Alloc(allocator, 640 * 400);
    memset(fake_Assets.music_room.background.pixels, 8, 640 * 400);
    fixture->marker.advance = 8;
    fixture->marker.rows[0] = 0x8000;
    for (size_t i = 0; i <= MUSIC_ROOM_QUIT; i++) {
        fake_Assets.music_room.choices[i] =
            (FONTS_TEXT) { &fixture->marker, 1 };
    }
    for (size_t i = 0; i < MUSIC_ROOM_TRACK_COUNT; i++) {
        fake_Assets.music_room.comments[i][0] =
            (FONTS_TEXT) { &fixture->marker, 1 };
    }
    Video_Init(allocator);
    Palette_Bind(Video_SetDac);
    Text_InitRam();
    MusicRoom_Init();
    M_Begin(keys);
}

static STEP M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

static void M_Move(const uint16_t keys)
{
    M_Edge(0);
    M_Edge(keys);
}

TEST(playback_is_ordered_and_requires_release)
{
    FIXTURE fixture;
    M_Init(&fixture, GAME_KEY_OK);
    CHECK_EQ_INT(Fake_CallCount("Input_Keep"), 1);
    CHECK_EQ_INT(g_Video->pages[0][40 * 640 + 16], 15);
    CHECK_EQ_INT(g_Video->pages[1][40 * 640 + 16], 15);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 304], 15);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(M_Commands(), 0);
    CHECK(!M_Poll(0).sensed);
    M_Move(GAME_KEY_DOWN | GAME_KEY_OK);
    CHECK_EQ_INT(M_Commands(), 3);
    CHECK_EQ_INT(M_Song(), MUSIC_SELECT);
    for (size_t i = 0; i < 5; i++) {
        M_Edge(GAME_KEY_DOWN | GAME_KEY_OK);
    }
    CHECK_EQ_INT(M_Commands(), 3);
    M_Move(GAME_KEY_OK);
    CHECK_EQ_INT(M_Commands(), 6);
    CHECK_EQ_INT(M_Song(), MUSIC_SELECT);
    Arena_Free(&fixture.arena);
}

TEST(navigation_skips_blank_and_quit_waits_for_release)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    M_Move(GAME_KEY_UP);
    CHECK_EQ_INT(g_Video->pages[0][360 * 640 + 16] & 14, 14);
    M_Move(GAME_KEY_UP | GAME_KEY_OK);
    CHECK_EQ_INT(M_Song(), MUSIC_SCORE);
    CHECK_EQ_INT(M_Commands(), 3);
    M_Move(GAME_KEY_DOWN | GAME_KEY_OK);
    CHECK_EQ_INT(M_Commands(), 3);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    Arena_Free(&fixture.arena);
}

TEST(track_and_motion_survive_visit_but_reset_with_process)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    M_Move(GAME_KEY_DOWN | GAME_KEY_OK);
    M_Move(GAME_KEY_CANCEL);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    M_Begin(0);
    M_Edge(GAME_KEY_OK);
    CHECK_EQ_INT(M_Song(), MUSIC_SELECT);
    const uint8_t *const page = g_Video->pages[g_Video->visible_page];
    uint8_t *const retained = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memcpy(retained, page, VIDEO_VISIBLE_SIZE);
    MusicRoom_Init();
    M_Begin(0);
    CHECK(
        memcmp(
            retained, g_Video->pages[g_Video->visible_page], VIDEO_VISIBLE_SIZE)
        != 0);
    M_Edge(GAME_KEY_OK);
    CHECK_EQ_INT(M_Song(), MUSIC_OP);
    Mem_Free(retained);
    Arena_Free(&fixture.arena);
}

TEST(simultaneous_play_cancel_updates_both_pages_before_exit)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    M_Edge(GAME_KEY_OK | GAME_KEY_CANCEL);
    CHECK_EQ_INT(M_Commands(), 3);
    CHECK(!M_Poll(0).sensed);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    CHECK_EQ_INT(g_Video->pages[1][64 * 640 + 304] & 14, 14);
    Arena_Free(&fixture.arena);
}
