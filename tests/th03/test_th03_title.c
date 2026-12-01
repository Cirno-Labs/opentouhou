#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/opening.h"
#include "th03/screens/title.h"

#include "core/base/arena.h"

#include <string.h>

static uint8_t m_Audio[4];
static size_t m_AudioCount;

void Audio_StopSong(void)
{
    CHECK(m_AudioCount < ARRAY_SIZE(m_Audio));
    m_Audio[m_AudioCount++] = 0;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_OP);
    CHECK(m_AudioCount < ARRAY_SIZE(m_Audio));
    m_Audio[m_AudioCount++] = 1;
}

void Audio_StartSong(void)
{
    CHECK(m_AudioCount < ARRAY_SIZE(m_Audio));
    m_Audio[m_AudioCount++] = 2;
}

static void M_Init(ARENA *const arena, OPENING_ASSETS *const assets)
{
    m_AudioCount = 0;
    Arena_Init(arena, "TH03 title test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Palette_Init();
    Text_InitRam();
    memset(assets, 0, sizeof(*assets));
    assets->title.width = assets->background.width = 640;
    assets->title.height = assets->background.height = 400;
    assets->title.pixels = Arena_Alloc(arena, VIDEO_VISIBLE_SIZE);
    assets->background.pixels = Arena_Alloc(arena, VIDEO_VISIBLE_SIZE);
    memset(assets->title.pixels, 15, VIDEO_VISIBLE_SIZE);
    memset(assets->background.pixels, 3, VIDEO_VISIBLE_SIZE);
    assets->title.pixels[160] = 11;
    assets->background.palette[3] = (GFX_COLOR) { 0x33, 0x66, 0x99, 255 };
}

TEST(cold_reveal_flips_shifted_pages_and_finishes_at_the_complete_background)
{
    ARENA arena;
    OPENING_ASSETS assets;
    M_Init(&arena, &assets);
    SESSION session = {};
    WAIT_CLOCK clock = {};
    Video_SetMode(VIDEO_200_LINES);
    Title_Begin(&assets.title, &assets.background, &session, &clock);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(m_AudioCount, 2);
    CHECK_EQ_INT(m_Audio[0], 0);
    CHECK_EQ_INT(m_Audio[1], 1);
    CHECK(session.fast_title);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->pages[0][158], 11);
    CHECK_EQ_INT(g_Video->pages[1][160], 11);
    CHECK(!Title_Update());
    for (int edge = 1; edge <= 178; edge++) {
        Wait_VSync(&clock);
        const bool complete = Title_Update();
        CHECK_EQ_INT(m_AudioCount, edge < 160 ? 2 : 3);
        CHECK_EQ_INT(complete, edge == 178);
        if (edge == 1) {
            CHECK_EQ_INT(g_Video->visible_page, 0);
            CHECK_EQ_INT(g_Video->pages[1][156], 11);
        }
        if (edge == 72) {
            CHECK_EQ_INT(g_Palette->colors[15][0], 144);
            CHECK_EQ_INT(g_Palette->tone, 100);
        }
    }
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->palette[3].red, 0x33);
    CHECK_EQ_INT(g_Video->palette[3].green, 0x66);
    CHECK_EQ_INT(g_Video->palette[3].blue, 0x99);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 3);
        CHECK_EQ_INT(g_Video->pages[1][i], 3);
    }
    const VIDEO before = *g_Video;
    CHECK(Title_Update());
    CHECK(memcmp(&before, g_Video, sizeof(before)) == 0);
    CHECK_EQ_INT(m_Audio[2], 2);
    CHECK_EQ_INT(m_AudioCount, 3);
    Arena_Free(&arena);
}

TEST(fast_return_uses_twenty_six_aligned_waits_and_toggles_the_resident_flag)
{
    ARENA arena;
    OPENING_ASSETS assets;
    M_Init(&arena, &assets);
    SESSION session = { .fast_title = true };
    WAIT_CLOCK clock = {};
    Video_SetMode(VIDEO_200_LINES);
    Title_Begin(&assets.title, &assets.background, &session, &clock);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(m_AudioCount, 3);
    CHECK_EQ_INT(m_Audio[0], 0);
    CHECK_EQ_INT(m_Audio[1], 1);
    CHECK_EQ_INT(m_Audio[2], 2);
    CHECK(!session.fast_title);
    CHECK_EQ_INT(g_Palette->tone, 0);
    for (int edge = 1; edge <= 26; edge++) {
        Wait_VSync(&clock);
        CHECK_EQ_INT(Title_Update(), edge == 26);
        CHECK_EQ_INT(g_Palette->tone, edge < 25 ? edge * 4 : 100);
    }
    CHECK(Title_Update());
    CHECK_EQ_INT(m_AudioCount, 3);
    CHECK_EQ_INT(session.seed, 0);
    Arena_Free(&arena);
}

TEST(return_fade_stays_complete_after_a_counter_reset)
{
    ARENA arena;
    OPENING_ASSETS assets;
    M_Init(&arena, &assets);
    WAIT_CLOCK clock = {};
    Title_BeginReturn(&assets.title, &assets.background, &clock);
    for (size_t edge = 0; edge < 26; edge++) {
        Wait_VSync(&clock);
        Title_Update();
    }
    CHECK(Title_Update());
    Wait_ResetFrame(&clock);
    CHECK(Title_Update());
    Arena_Free(&arena);
}
