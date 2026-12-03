#include "tests/test.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/screens/title.h"

static unsigned m_Stops;
static unsigned m_Loads;
static unsigned m_Starts;
static unsigned m_Edge;
static bool m_FailSong;

void Audio_StopSong(void)
{
    CHECK_EQ_INT(m_Edge, 0);
    m_Stops++;
}

RESULT Audio_LoadSong(const char *const base)
{
    CHECK_EQ_STR(base, "op");
    CHECK_EQ_INT(m_Edge, 97);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(m_Starts, 0);
    m_Loads++;
    FAIL_IF(m_FailSong, "Synthetic title song failure");
    return OK;
}

void Audio_StartSong(void)
{
    CHECK_EQ_INT(m_Edge, 97);
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(g_Palette->tone, 200);
    m_Starts++;
}

static void M_Load(TITLE_ASSETS *const assets, WAIT_CLOCK *const clock)
{
    memset(assets, 0, sizeof(*assets));
    for (size_t cel = 0; cel < 6; cel++) {
        PI_IMAGE *const slide = &assets->slides[cel];
        slide->width = 640;
        slide->height = 108;
        uint8_t *const pixels = Mem_Alloc(640 * 108);
        memset(pixels, cel + 1, 640 * 108);
        slide->pixels = pixels;
        for (size_t color = 0; color < 16; color++) {
            slide->palette[color] = (GFX_COLOR) {
                color * 17,
                (15 - color) * 17,
                255,
                255,
            };
        }
    }
    assets->background.width = 640;
    assets->background.height = 400;
    uint8_t *const background = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        background[i] = i % 16;
    }
    assets->background.pixels = background;
    for (size_t color = 0; color < 16; color++) {
        assets->background.palette[color] = (GFX_COLOR) {
            (15 - color) * 17,
            color * 17,
            255,
            255,
        };
    }
    m_Stops = m_Loads = m_Starts = m_Edge = 0;
    m_FailSong = false;
    Video_Init(&g_HeapAllocator);
    Palette_Init();
    Wait_Init(clock);
    Wait_Begin(clock, 0);
}

static void M_End(TITLE_ASSETS *const assets)
{
    Title_End();
    Title_End();
    Video_Shutdown();
    for (size_t i = 0; i < 6; i++) {
        Mem_Free(assets->slides[i].pixels);
    }
    Mem_Free(assets->background.pixels);
}

static bool M_Update(void)
{
    bool complete = true;
    CHECK(Result_Ignore(Title_Update(&complete)));
    return complete;
}

TEST(title_preserves_slide_waits_palette_reveals_and_demo_music)
{
    for (unsigned demo = 0; demo < 2; demo++) {
        TITLE_ASSETS assets;
        WAIT_CLOCK clock;
        M_Load(&assets, &clock);
        Title_Begin(&assets, &clock, demo != 0);
        CHECK_EQ_INT(m_Stops, demo == 0 ? 1 : 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(g_Video->pages[0][38 * 640], 15);
        CHECK_EQ_INT(g_Video->pages[1][38 * 640], 15);
        CHECK(!M_Update());
        for (m_Edge = 1; m_Edge <= 175; m_Edge++) {
            CHECK(Wait_VSync(&clock));
            CHECK_EQ_INT(M_Update(), m_Edge == 175);
            if (m_Edge < 69) {
                CHECK_EQ_INT(g_Palette->tone, ((m_Edge - 1) / 4) * 6);
                CHECK_EQ_INT(g_Video->pages[0][38 * 640], 15);
                CHECK_EQ_INT(g_Video->pages[1][38 * 640], 15);
            } else if (m_Edge < 97) {
                const unsigned frame = m_Edge - 69;
                const unsigned cel = frame < 24 ? frame / 4 + 1 : 6;
                CHECK_EQ_INT(g_Palette->tone, 100 + 2 * frame);
                CHECK_EQ_INT(g_Video->visible_page, cel % 2);
                CHECK_EQ_INT(g_Video->drawing_page, 1 - cel % 2);
                CHECK_EQ_INT(g_Video->pages[cel % 2][38 * 640], cel);
                CHECK_EQ_INT(g_Video->pages[cel % 2][37 * 640], 15);
                CHECK_EQ_INT(m_Loads, 0);
            } else {
                CHECK_EQ_INT(m_Loads, demo == 0 ? 1 : 0);
                CHECK_EQ_INT(m_Starts, m_Loads);
                CHECK_EQ_INT(g_Palette->tone, 100);
                CHECK(
                    memcmp(
                        g_Video->pages[0], assets.background.pixels,
                        VIDEO_VISIBLE_SIZE)
                    == 0);
                CHECK(
                    memcmp(
                        g_Video->pages[1], assets.background.pixels,
                        VIDEO_VISIBLE_SIZE)
                    == 0);
                CHECK_EQ_INT(g_Video->visible_page, 0);
                CHECK_EQ_INT(g_Video->drawing_page, 0);
                if (m_Edge < 112) {
                    CHECK_EQ_INT(
                        g_Palette->colors[0][0], 240 - (m_Edge - 97) * 16);
                    CHECK_EQ_INT(g_Palette->colors[1][0], 255);
                } else if (m_Edge < 175) {
                    const unsigned white = 252 - (m_Edge - 112) * 4;
                    CHECK_EQ_INT(g_Palette->colors[0][0], 16);
                    CHECK_EQ_INT(g_Palette->colors[15][0], white);
                    CHECK_EQ_INT(g_Palette->colors[1][2], 255);
                    CHECK_EQ_INT(g_Palette->colors[15][1], 255);
                } else {
                    for (size_t color = 0; color < 16; color++) {
                        CHECK_EQ_INT(
                            g_Palette->colors[color][0],
                            assets.background.palette[color].red);
                        CHECK_EQ_INT(
                            g_Palette->colors[color][1],
                            assets.background.palette[color].green);
                        CHECK_EQ_INT(
                            g_Palette->colors[color][2],
                            assets.background.palette[color].blue);
                    }
                }
            }
            const PALETTE_STATE before = *g_Palette;
            const uint16_t count = clock.count1;
            CHECK_EQ_INT(M_Update(), m_Edge == 175);
            CHECK(memcmp(&before, g_Palette, sizeof(before)) == 0);
            CHECK_EQ_INT(clock.count1, count);
        }
        M_End(&assets);
    }
}

TEST(failed_title_song_load_stops_before_background_and_needs_end)
{
    TITLE_ASSETS assets;
    WAIT_CLOCK clock;
    M_Load(&assets, &clock);
    Title_Begin(&assets, &clock, false);
    m_FailSong = true;
    for (m_Edge = 1; m_Edge < 97; m_Edge++) {
        Wait_VSync(&clock);
        CHECK(!M_Update());
    }
    Wait_VSync(&clock);
    bool complete = true;
    CHECK(!Result_Ignore(Title_Update(&complete)));
    CHECK(!complete);
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->pages[0][38 * 640], 6);
    CHECK_EQ_INT(g_Video->pages[1][38 * 640], 5);
    CHECK(!Result_Ignore(Title_Update(&complete)));
    CHECK(!complete);
    CHECK_EQ_INT(m_Loads, 1);
    Title_End();
    m_Edge = 0;
    m_Loads = 0;
    Title_Begin(&assets, &clock, true);
    CHECK(!M_Update());
    M_End(&assets);
}
