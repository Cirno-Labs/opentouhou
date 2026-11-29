#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/th02_tram.h"
#include "th02/audio.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"
#include "th02/screens/title.h"

#include "core/base/arena.h"

#include <string.h>

TEST(flash_emits_audio_before_drawing_and_finishes_after_eighteen_waits)
{
    ARENA arena;
    Arena_Init(&arena, "Title flash test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    memset(g_Video->pages[0], 2, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 3, VIDEO_PAGE_SIZE);
    Video_SetSplit(150, 20, 70);

    Palette_Init();
    Draw_ClipReset();
    uint8_t pixels[3][32];
    const uint8_t title_pixels[32] = { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
                                       2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
                                       2, 2, 2, 2, 2, 2, 2, 2, 2, 2 };
    const uint8_t menu_pixels[32] = { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
                                      3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
                                      3, 3, 3, 3, 3, 3, 3, 3, 3, 3 };
    TITLE_ASSETS assets = {
        .menu_background.view = { menu_pixels, 16, 2 },
        .title_background.view = { title_pixels, 16, 2 },
    };
    for (size_t i = 0; i < 3; i++) {
        memset(pixels[i], i + 5, sizeof(pixels[i]));
        assets.flash[i] = (TITLE_FLASH_IMAGE) { pixels[i], 16, 2 };
    }
    Fake_Reset();
    Title_Begin(&assets, 3);
    TITLE_EVENTS events = { 0 };
    for (size_t calls = 0; calls < 64; calls++) {
        events = Title_Update();
        if (Fake_CallCount("Audio_ForceEffect") != 0) {
            break;
        }
    }
    CHECK_EQ_INT(Fake_CallCount("Audio_ForceEffect"), 1);
    CHECK_EQ_INT(
        Fake_GetReturn("Audio_ForceEffect:id", -1), SOUND_EFFECT_PILLAR);
    CHECK_EQ_INT(events.wait, TITLE_READY);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][640], 2);
    for (size_t frame = 0; frame < 18; frame++) {
        events = Title_Update();
        CHECK_EQ_INT(Fake_CallCount("Audio_ForceEffect"), 1);
        CHECK_EQ_INT(events.release_images, 0);
        CHECK_EQ_INT(events.wait, TITLE_WAIT_FRAMES);
        CHECK_EQ_INT(events.count, 1);
        CHECK_EQ_INT(g_Video->visible_page, 1 - frame % 2);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Palette->tone, frame % 3 == 0 ? 150 : 100);
        const uint8_t color = frame < 5 ? 5 : frame < 10 ? 6 : 7;
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(
                g_Video->pages[0][i],
                i < 16 || (i >= 640 && i < 656) ? color : 2);
            CHECK_EQ_INT(g_Video->pages[1][i], 3);
        }
        CHECK_EQ_INT(g_Video->first_lines, 150);
        CHECK_EQ_INT(g_Video->first_address, 20);
        CHECK_EQ_INT(g_Video->second_address, 70);
    }
    events = Title_Update();
    CHECK_EQ_INT(Fake_CallCount("Audio_ForceEffect"), 1);
    CHECK_EQ_INT(events.release_images, 0x1c);
    CHECK_EQ_INT(events.wait, TITLE_READY);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Palette->tone, 100);
    Arena_Free(&arena);
}

TEST(title_sequence_preserves_demo_branches_and_distinct_waits)
{
    for (uint8_t demo = 0; demo < 2; demo++) {
        Fake_Reset();
        ARENA arena;
        Arena_Init(&arena, "Title sequence test", 1024 * 1024);
        Video_Init(Arena_Allocator(&arena));
        memset(g_Video->pages[0], 6, VIDEO_PAGE_SIZE);
        memset(g_Video->pages[1], 9, VIDEO_PAGE_SIZE);

        TestTram_Fill(0x39, 0x39);
        Draw_ClipReset();

        Draw_ChargerInit();

        Palette_Init();
        GAIJI glyphs;
        memset(&glyphs, 0xff, sizeof(glyphs));
        const uint8_t pixels[16] = { 0 };
        TITLE_ASSETS assets = {
            .menu_background.view = { pixels, 16, 1 },
            .title_background.view = { pixels, 16, 1 },
            .flash = { { pixels, 16, 1 },
                       { pixels, 16, 1 },
                       { pixels, 16, 1 } },
            .glyphs = &glyphs,
        };
        for (size_t i = 0; i < 16; i++) {
            assets.menu_palette[i] = (GFX_COLOR) { i * 17, 34, 51, 255 };
        }
        const uint8_t demo_num = demo != 0 ? 3 : 0;
        const bool cold = demo_num == 0;
        Title_Begin(&assets, demo_num);
        uint32_t frame_waits = 0;
        uint32_t vsync_waits = 0;
        uint8_t releases = 0;
        size_t door_frames = 0;
        bool complete = false;
        for (size_t calls = 0; calls < 256; calls++) {
            const TITLE_EVENTS events = Title_Update();
            CHECK((releases & events.release_images) == 0);
            releases |= events.release_images;
            if (events.wait == TITLE_WAIT_FRAMES) {
                frame_waits += events.count;
                if (door_frames < 50) {
                    CHECK_EQ_INT(events.count, 1);
                    CHECK_EQ_INT(g_Palette->tone, 200 - door_frames * 2);
                    static TEST_TRAM tram;
                    TestTram_Read(&tram);
                    for (size_t y = 0; y < 25; y++) {
                        for (size_t x = 0; x < 80; x++) {
                            const bool open = door_frames >= 39
                                || (x >= 39 - door_frames
                                    && x <= 40 + door_frames);
                            CHECK_EQ_INT(tram.cells[y * 80 + x].code, ' ');
                            CHECK_EQ_INT(
                                tram.cells[y * 80 + x].attribute,
                                open ? 0xe1 : 5);
                        }
                    }
                    door_frames++;
                }
            } else if (events.wait == TITLE_WAIT_VSYNC) {
                CHECK_EQ_INT(events.count, 1);
                vsync_waits += events.count;
            } else if (events.wait == TITLE_COMPLETE) {
                complete = true;
                break;
            }
        }
        CHECK(complete);
        CHECK_EQ_INT(door_frames, 50);
        CHECK_EQ_INT(frame_waits, 86);
        CHECK_EQ_INT(vsync_waits, 103);
        CHECK_EQ_INT(Fake_CallCount("Audio_ForceEffect"), 1);
        CHECK_EQ_INT(
            Fake_GetReturn("Audio_ForceEffect:id", -1), SOUND_EFFECT_PILLAR);
        CHECK_EQ_INT(Fake_CallCount("Audio_LoadSong"), cold ? 1 : 0);
        CHECK_EQ_INT(
            Fake_GetReturn("Audio_LoadSong:song", -1), cold ? MUSIC_OP : -1);
        CHECK_EQ_INT(Fake_CallCount("Audio_StartSong"), cold ? 1 : 0);
        CHECK_EQ_INT(Fake_CallCount("Audio_StopSong"), 0);
        CHECK_EQ_INT(releases, 31);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Palette->tone, 100);
        CHECK_EQ_INT(g_DrawGrcg->mode, 0);
        for (size_t i = 0; i < 16; i++) {
            CHECK_EQ_INT(g_Video->palette[i].red, i * 17);
            CHECK_EQ_INT(g_Video->palette[i].green, 34);
            CHECK_EQ_INT(g_Video->palette[i].blue, 51);
            CHECK_EQ_INT(g_Video->palette[i].alpha, 255);
        }
        CHECK(
            memcmp(g_Video->pages[0], g_Video->pages[1], VIDEO_VISIBLE_SIZE)
            == 0);
        for (size_t i = VIDEO_VISIBLE_SIZE; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(g_Video->pages[0][i], 6);
            CHECK_EQ_INT(g_Video->pages[1][i], 9);
        }
        static TEST_TRAM tail;
        TestTram_Read(&tail);
        for (size_t i = 2000; i < TRAM_PLANE_CELLS; i++) {
            CHECK_EQ_INT(tail.cells[i].code, 0x39);
            CHECK_EQ_INT(tail.cells[i].attribute, 0x39);
        }
        const TITLE_EVENTS events = Title_Update();
        CHECK_EQ_INT(events.wait, TITLE_COMPLETE);
        CHECK_EQ_INT(events.demo_num, 0);
        CHECK_EQ_INT(events.release_images, 0);
        Arena_Free(&arena);
    }
}
