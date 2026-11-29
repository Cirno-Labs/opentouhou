#include "tests/test.h"
#include "tests/th02/th02_palette.h"
#include "th02/input.h"
#include "th02/screens/music_room.h"

#include "core/base/memory.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    MUSIC_ROOM_ASSETS assets;
    TITLE_ASSETS menu;
    uint8_t background[VIDEO_VISIBLE_SIZE];
    uint8_t menu_pixels[VIDEO_VISIBLE_SIZE];
    uint16_t rows[16];
    DRAW_TEXT_GLYPH glyph;
    MUSIC_ROOM_AUDIO_REQUEST audio[8];
    int audio_count;
} FIXTURE;

static void M_RecordAudio(
    void *const context, const MUSIC_ROOM_AUDIO_REQUEST *const request)
{
    FIXTURE *const fixture = context;
    CHECK(fixture->audio_count < 8);
    fixture->audio[fixture->audio_count++] = *request;
}

static FIXTURE *M_Init(void)
{
    TestPalette_Zero();
    FIXTURE *const fixture = calloc(1, sizeof(*fixture));
    CHECK(fixture != nullptr);
    Video_Init(&g_HeapAllocator);
    for (int page = 0; page < 2; page++) {
        memset(g_Video->pages[page], 6, VIDEO_PAGE_SIZE);
    }
    Video_SetSplit(123, 41, 82);
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();
    memset(fixture->background, 2, sizeof(fixture->background));
    memset(fixture->menu_pixels, 4, sizeof(fixture->menu_pixels));
    fixture->assets.background.view =
        (TITLE_FLASH_IMAGE) { fixture->background, 640, 400 };
    fixture->menu.menu_background.view =
        (TITLE_FLASH_IMAGE) { fixture->menu_pixels, 640, 400 };
    for (int i = 0; i < 16; i++) {
        fixture->rows[i] = 0x8000;
        fixture->assets.background.palette[i] =
            (GFX_COLOR) { i * 17, 0, 0, 255 };
        fixture->menu.menu_background.palette[i] =
            fixture->menu.menu_palette[i] = (GFX_COLOR) { 0, i * 17, 0, 255 };
    }
    fixture->glyph = (DRAW_TEXT_GLYPH) { fixture->rows, false };
    for (int i = 0; i <= MUSIC_ROOM_QUIT; i++) {
        fixture->assets.choices[i].glyphs = &fixture->glyph;
        fixture->assets.choices[i].count = 1;
    }
    fixture->assets.comments[0][0].glyphs = &fixture->glyph;
    fixture->assets.comments[0][0].count = 1;
    fixture->assets.comments[0][1].glyphs = &fixture->glyph;
    fixture->assets.comments[0][1].count = 1;
    MusicRoom_Init();
    return fixture;
}

static void M_Free(FIXTURE *const fixture)
{
    Mem_Free(g_Video->pages[0]);
    free(fixture);
}

static void M_Hidden(void)
{
    for (int page = 0; page < 2; page++) {
        for (size_t i = VIDEO_VISIBLE_SIZE; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(g_Video->pages[page][i], 6);
        }
    }
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 41);
    CHECK_EQ_INT(g_Video->second_address, 82);
}

TEST(begin_composes_both_pages_and_quit_restores_the_menu)
{
    FIXTURE *const fixture = M_Init();
    MusicRoom_Begin(
        &fixture->assets, &fixture->menu, false, false, M_RecordAudio, fixture);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, 255);
    CHECK(
        memcmp(g_Video->pages[0], g_Video->pages[1], VIDEO_VISIBLE_SIZE) == 0);
    CHECK_EQ_INT(g_Video->pages[0][96 * 640 + 16], 15);
    CHECK_EQ_INT(g_Video->pages[0][112 * 640 + 16], 3);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 160], 15);
    CHECK_EQ_INT(g_Video->pages[0][80 * 640 + 304], 13);
    CHECK_EQ_INT(g_Video->pages[0][0], 2);
    M_Hidden();
    CHECK(MusicRoom_Update(GAME_KEY_UP).wait_frame);
    MusicRoom_Update(0);
    MusicRoom_Update(GAME_KEY_UP);
    MusicRoom_Update(0);
    CHECK(MusicRoom_Update(GAME_KEY_OK).wait_frame);
    CHECK(MusicRoom_Update(0).done);
    CHECK_EQ_INT(fixture->audio_count, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->palette[15].green, 255);
    CHECK_EQ_INT(g_Video->palette[15].red, 0);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    for (int i = 0; i < 4; i++) {
        CHECK_EQ_INT(g_Grcg->tiles[i], 0);
    }
    for (int page = 0; page < 2; page++) {
        for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
            CHECK_EQ_INT(g_Video->pages[page][i], 4);
        }
    }
    M_Hidden();
    M_Free(fixture);
}

TEST(play_loads_both_profiles_before_playing_and_keeps_the_midi_state)
{
    for (int possible = 0; possible < 2; possible++) {
        for (int active = 0; active < 2; active++) {
            FIXTURE fixture = {};
            MusicRoom_Init();
            MusicRoom_Begin(
                nullptr, nullptr, possible != 0, active != 0, M_RecordAudio,
                &fixture);
            MusicRoom_Update(0);
            MusicRoom_Update(GAME_KEY_DOWN);
            MusicRoom_Update(0);
            CHECK(MusicRoom_Update(GAME_KEY_OK).wait_frame);
            CHECK_EQ_INT(fixture.audio_count, 3);
            CHECK_EQ_INT(fixture.audio[0].action, MUSIC_ROOM_LOAD);
            CHECK(fixture.audio[0].midi == (possible != 0));
            CHECK_EQ_INT(fixture.audio[1].action, MUSIC_ROOM_LOAD);
            CHECK(!fixture.audio[1].midi);
            CHECK_EQ_INT(fixture.audio[2].action, MUSIC_ROOM_PLAY);
            CHECK(fixture.audio[2].midi == (active != 0));
            for (int event = 0; event < 3; event++) {
                CHECK_EQ_INT(fixture.audio[event].track, 1);
            }
            MusicRoom_Update(0);
            CHECK_EQ_INT(fixture.audio_count, 3);
        }
    }
}

TEST(play_and_cancel_finish_the_frame_before_waiting_for_release)
{
    FIXTURE fixture = {};
    MusicRoom_Init();
    MusicRoom_Begin(nullptr, nullptr, false, false, M_RecordAudio, &fixture);
    MusicRoom_Update(0);
    CHECK(MusicRoom_Update(GAME_KEY_SHOT | GAME_KEY_CANCEL).wait_frame);
    CHECK(MusicRoom_Update(0).done);
    CHECK(MusicRoom_Update(0xffff).done);
    CHECK_EQ_INT(fixture.audio_count, 3);
}

TEST(new_cancel_during_a_play_wait_does_not_replace_the_original_mask)
{
    MusicRoom_Init();
    MusicRoom_Begin(nullptr, nullptr, false, false, nullptr, nullptr);
    MusicRoom_Update(0);
    MusicRoom_Update(GAME_KEY_SHOT);
    CHECK(MusicRoom_Update(GAME_KEY_CANCEL).wait_frame);
    MusicRoom_Update(0);
    CHECK(MusicRoom_Update(GAME_KEY_CANCEL).wait_frame);
    CHECK(MusicRoom_Update(0).done);
}

TEST(quit_selection_never_loads_a_song_and_waits_for_release)
{
    FIXTURE fixture = {};
    MusicRoom_Init();
    MusicRoom_Begin(nullptr, nullptr, false, false, M_RecordAudio, &fixture);
    MusicRoom_Update(0);
    MusicRoom_Update(GAME_KEY_UP);
    MusicRoom_Update(0);
    CHECK(MusicRoom_Update(GAME_KEY_OK).wait_frame);
    CHECK(!MusicRoom_Update(0xffff).done);
    CHECK(MusicRoom_Update(0).done);
    CHECK_EQ_INT(fixture.audio_count, 0);
}
