#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/music_room.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    MUSIC_ROOM_ASSETS assets;
    TEXT_GLYPH marker;
    WAIT_CLOCK clock;
} FIXTURE;

static uint8_t m_Commands;
static MUSIC_ID m_Song;

void Audio_StopSong(void)
{
    CHECK_EQ_INT(m_Commands++ % 3, 0);
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(m_Commands++ % 3, 1);
    m_Song = song;
}

void Audio_StartSong(void)
{
    CHECK_EQ_INT(m_Commands++ % 3, 2);
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    m_Commands = 0;
    Arena_Init(&fixture->arena, "Music Room test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    fixture->assets.background.width = 640;
    fixture->assets.background.height = 400;
    fixture->assets.background.pixels = Allocator_Alloc(allocator, 640 * 400);
    memset(fixture->assets.background.pixels, 8, 640 * 400);
    fixture->marker.advance = 8;
    fixture->marker.rows[0] = 0x8000;
    for (size_t i = 0; i <= MUSIC_ROOM_QUIT; i++) {
        fixture->assets.choices[i] = (FONTS_TEXT) { &fixture->marker, 1 };
    }
    for (size_t i = 0; i < MUSIC_ROOM_TRACK_COUNT; i++) {
        fixture->assets.comments[i][0] = (FONTS_TEXT) { &fixture->marker, 1 };
    }
    Video_Init(allocator);
    Palette_Init();
    Text_InitRam();
    MusicRoom_Init();
    MusicRoom_Begin(&fixture->assets, &fixture->clock);
}

static MUSIC_ROOM_EVENTS M_Poll(const uint16_t keys)
{
    const INPUT_FRAME input = { .players = { keys, 0 } };
    return MusicRoom_Update(&input);
}

static MUSIC_ROOM_EVENTS M_Edge(FIXTURE *const fixture, const uint16_t keys)
{
    Wait_VSync(&fixture->clock);
    return M_Poll(keys);
}

static void M_Move(FIXTURE *const fixture, const uint16_t keys)
{
    M_Edge(fixture, 0);
    M_Edge(fixture, keys);
}

TEST(playback_is_ordered_and_requires_release)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][40 * 640 + 16], 15);
    CHECK_EQ_INT(g_Video->pages[1][40 * 640 + 16], 15);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 304], 15);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(M_Poll(GAME_KEY_OK).sensed);
    CHECK_EQ_INT(m_Commands, 0);
    CHECK(!M_Poll(0).sensed);
    M_Move(&fixture, GAME_KEY_DOWN | GAME_KEY_OK);
    CHECK_EQ_INT(m_Commands, 3);
    CHECK_EQ_INT(m_Song, MUSIC_SELECT);
    for (size_t i = 0; i < 5; i++) {
        M_Edge(&fixture, GAME_KEY_DOWN | GAME_KEY_OK);
    }
    CHECK_EQ_INT(m_Commands, 3);
    M_Move(&fixture, GAME_KEY_OK);
    CHECK_EQ_INT(m_Commands, 6);
    CHECK_EQ_INT(m_Song, MUSIC_SELECT);
    Arena_Free(&fixture.arena);
}

TEST(navigation_skips_blank_and_quit_waits_for_release)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Poll(0);
    M_Move(&fixture, GAME_KEY_UP);
    CHECK_EQ_INT(g_Video->pages[0][360 * 640 + 16] & 14, 14);
    M_Move(&fixture, GAME_KEY_UP | GAME_KEY_OK);
    CHECK_EQ_INT(m_Song, MUSIC_SCORE);
    CHECK_EQ_INT(m_Commands, 3);
    M_Move(&fixture, GAME_KEY_DOWN | GAME_KEY_OK);
    CHECK_EQ_INT(m_Commands, 3);
    CHECK(!M_Edge(&fixture, GAME_KEY_OK).complete);
    CHECK(M_Edge(&fixture, 0).complete);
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
    M_Init(&fixture);
    M_Poll(0);
    M_Move(&fixture, GAME_KEY_DOWN | GAME_KEY_OK);
    M_Move(&fixture, GAME_KEY_CANCEL);
    CHECK(M_Edge(&fixture, 0).complete);
    MusicRoom_Begin(&fixture.assets, &fixture.clock);
    M_Poll(0);
    M_Edge(&fixture, GAME_KEY_OK);
    CHECK_EQ_INT(m_Song, MUSIC_SELECT);
    const uint8_t *const page = g_Video->pages[g_Video->visible_page];
    uint8_t *const retained = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memcpy(retained, page, VIDEO_VISIBLE_SIZE);
    MusicRoom_Init();
    MusicRoom_Begin(&fixture.assets, &fixture.clock);
    M_Poll(0);
    CHECK(
        memcmp(
            retained, g_Video->pages[g_Video->visible_page], VIDEO_VISIBLE_SIZE)
        != 0);
    M_Edge(&fixture, GAME_KEY_OK);
    CHECK_EQ_INT(m_Song, MUSIC_OP);
    Mem_Free(retained);
    Arena_Free(&fixture.arena);
}

TEST(simultaneous_play_cancel_updates_both_pages_before_exit)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Poll(0);
    M_Edge(&fixture, GAME_KEY_OK | GAME_KEY_CANCEL);
    CHECK_EQ_INT(m_Commands, 3);
    CHECK(!M_Poll(0).sensed);
    CHECK(M_Edge(&fixture, 0).complete);
    CHECK_EQ_INT(g_Video->pages[1][64 * 640 + 304] & 14, 14);
    Arena_Free(&fixture.arena);
}
