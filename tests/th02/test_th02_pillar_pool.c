#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/playfield.h"
#include "tests/th02/th02_player_graphics.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_video.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/pillar_pool.h"
#include "th02/player.h"

#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    TEST_PLAYER_GRAPHICS graphics;
    int16_t scroll;
} FIXTURE;

static void M_Init(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    TestPlayerGraphics_Init(&f->graphics);
    Random_Reset();
    Player_Init();
    Background_Init();
    PillarPool_Init();
    PillarPool_BeginStage(3);
}

static void M_Free(FIXTURE *const f)
{
    TestPlayerGraphics_Free(&f->graphics);
}

static void M_SetPages(const uint8_t back, const int16_t scroll)
{
    fake_Playfield = (PLAYFIELD_PAGES) { back, back, scroll };
}

TEST(stage_reset_frees_pillars_and_enables_only_stages_three_and_five)
{
    FIXTURE f;
    M_Init(&f);
    for (uint8_t stage = 0; stage < 6; stage++) {
        PillarPool_Enable();
        PillarPool_Add(224, 96, 160, 0x6f);
        PillarPool_BeginStage(stage);
        TestVideo_Fill(0, 0);
        M_SetPages(0, 0);
        PillarPool_Update(0, &f.graphics.patterns);
        CHECK_EQ_INT(g_Video->pages[0][88 * 640 + 216], 0);
        PillarPool_Add(224, 96, 3, 0x6f);
        M_SetPages(0, 0);
        PillarPool_Update(0, &f.graphics.patterns);
        CHECK_EQ_INT(
            g_Video->pages[0][88 * 640 + 216], stage == 3 || stage == 5);
    }
    M_Free(&f);
}

TEST(spawn_uses_first_free_slot_and_rejects_only_full_pool_or_invalid_x)
{
    FIXTURE f;
    M_Init(&f);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    PillarPool_Add(31, 80, 6, 0x6f);
    PillarPool_Add(416, 80, 6, 0x6f);
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    PillarPool_SetSpawnInterval(48);
    for (unsigned i = 0; i < 13; i++) {
        PillarPool_Add(i % 2 == 0 ? 32 : 415, 80, -1, 0x16f);
        Audio_UpdateEffects();
        TestSound_Check(&sound, i < 12 ? 6 : -1);
    }
    TestSound_Free(&sound);
    M_Free(&f);
}

TEST(startup_cleanup_advances_cel_before_update)
{
    FIXTURE f;
    M_Init(&f);
    PillarPool_Add(224, 96, 3, 0x6f);
    M_SetPages(0, f.scroll);
    PillarPool_Invalidate(0);
    CHECK_EQ_INT(g_Background->cache.dirty[11][5], 1);
    CHECK_EQ_INT(g_Background->cache.dirty[13][7], 1);
    M_SetPages(0, 399);
    PillarPool_Update(0, &f.graphics.patterns);
    CHECK_EQ_INT(g_Video->pages[0][87 * 640 + 216], 2);
    CHECK_EQ_INT(g_Video->pages[0][87 * 640 + 247], 2);
    CHECK_EQ_INT(g_Video->pages[0][86 * 640 + 216], 0);
    M_Free(&f);
}

TEST(disabled_pillars_are_inert_and_enabling_keeps_existing_slots)
{
    FIXTURE f;
    M_Init(&f);
    PillarPool_BeginStage(0);
    PillarPool_Add(224, 96, 3, 0x6f);
    M_SetPages(0, f.scroll);
    PillarPool_Invalidate(0);
    M_SetPages(0, 0);
    PillarPool_Update(0, &f.graphics.patterns);
    CHECK_EQ_INT(g_Video->pages[0][88 * 640 + 216], 0);
    PillarPool_Enable();
    M_SetPages(0, 0);
    PillarPool_Update(0, &f.graphics.patterns);
    CHECK_EQ_INT(g_Video->pages[0][88 * 640 + 216], 1);
    M_Free(&f);
}

TEST(pillar_grows_becomes_active_and_retracts_in_forty_one_frames)
{
    FIXTURE f;
    M_Init(&f);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    PillarPool_Add(224, 96, 3, 0x6f);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 6);
    uint32_t frame;
    for (frame = 0; frame <= 40; frame++) {
        M_SetPages(0, f.scroll);
        PillarPool_Invalidate(frame);
        M_SetPages(0, 399);
        PillarPool_Update(frame, &f.graphics.patterns);
        Audio_UpdateEffects();
        TestSound_Check(&sound, frame == 24 ? 7 : -1);
    }
    M_SetPages(0, f.scroll);
    PillarPool_Invalidate(frame);
    TestSound_Free(&sound);
    CHECK_EQ_INT(g_Video->pages[0][103 * 640 + 224], 15);
    M_Free(&f);
}

// Hashes a page eight pixels at a time.
static uint64_t M_HashPage(uint64_t hash, const uint8_t *const page)
{
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i += 8) {
        uint64_t pixels;
        memcpy(&pixels, page + i, sizeof(pixels));
        hash = (hash ^ pixels) * UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t M_HashValue(uint64_t hash, const uint32_t value)
{
    for (size_t byte = 0; byte < 4; byte++) {
        hash ^= (value >> (byte * 8)) & 255;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

// Runs three pillars for 160 frames on the drawing page page, with the
// background still or rolling, once for each lifetime of the first, and
// hashes the pool's order, the scroll, the pixels, the collision and the
// sound after every frame.
static uint64_t M_HashCycles(const uint8_t page, const bool rolling)
{
    const int16_t durations[] = { 0, 3, 160 };
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t duration = 0; duration < ARRAY_SIZE(durations); duration++) {
        FIXTURE f;
        M_Init(&f);
        TEST_SOUND sound;
        TestSound_Init(&sound);
        Video_AccessPage(page);
        fake_Player.current = (ENTITY_POINT) { 224, 96 };
        fake_Player.invincibility = 255;
        PillarPool_Add(224, 96, durations[duration], 111);
        PillarPool_Add(32, 112, 3, 103);
        PillarPool_Add(415, 128, 3, 111);
        for (uint32_t frame = 0; frame < 160; frame++) {
            f.scroll = rolling ? (int16_t)((frame * 7 + 399) % 400) : 0;
            M_SetPages(0, f.scroll);
            PillarPool_Invalidate(frame + 1);
            M_SetPages(0, f.scroll);
            PillarPool_Update(frame, &f.graphics.patterns);
            const int32_t values[] = {
                g_Player->hit,
                g_Random->cursor,
                g_Video->drawing_page,
            };
            for (size_t i = 0; i < ARRAY_SIZE(values); i++) {
                hash = M_HashValue(hash, (uint32_t)values[i]);
            }
            for (size_t x = 0; x < TILE_COLUMNS; x++) {
                hash = M_HashValue(hash, g_Background->cache.columns[x]);
                for (size_t y = 0; y < TILE_ROWS; y++) {
                    hash = M_HashValue(hash, g_Background->cache.dirty[x][y]);
                }
            }
            for (size_t back = 0; back < 2; back++) {
                hash = M_HashPage(hash, g_Video->pages[back]);
            }
            Audio_UpdateEffects();
            hash = TestSound_Hash(&sound, hash);
            Video_AccessPage(g_Video->drawing_page ^ 1);
        }
        TestSound_Free(&sound);
        M_Free(&f);
    }
    return hash;
}

TEST(pillar_cycles_on_page_0_with_a_still_background)
{
    CHECK(M_HashCycles(0, false) == UINT64_C(246305827301849327));
}

TEST(pillar_cycles_on_page_0_with_a_rolling_background)
{
    CHECK(M_HashCycles(0, true) == UINT64_C(5942188906185006791));
}

TEST(pillar_cycles_on_page_1_with_a_still_background)
{
    CHECK(M_HashCycles(1, false) == UINT64_C(8964738625282294719));
}

TEST(pillar_cycles_on_page_1_with_a_rolling_background)
{
    CHECK(M_HashCycles(1, true) == UINT64_C(6786748056123856503));
}
