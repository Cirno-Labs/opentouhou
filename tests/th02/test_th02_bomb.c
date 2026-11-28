#include "tests/test.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/random.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_sound.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bullets.h"
#include "th02/display/text.h"
#include "th02/effects.h"
#include "th02/player.h"
#include "th02/random.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

typedef struct {
    ARENA arena;

    BOMB_ASSETS assets;

    PLAYFIELD_PAGES pages;
    uint8_t slowdown;
    uint32_t frame;
    bool reduce;
    uint8_t tail[72];
    uint8_t pixels[8];
    bool fix_transition_overread;
    const uint8_t *transition_tail;
    TEST_SOUND sound;
    uint64_t pcm;
} FIXTURE;

typedef struct {
    BOMB bomb;
    PLAYER player;
    RANDOM_STATE random;
    SPARKS sparks;
    SCORE score;
    PERFORMANCE performance;
    PALETTE_STATE palette;
    uint8_t slowdown;
    uint64_t pcm;
} BOMB_SNAPSHOT;

static void M_Init(FIXTURE *const fixture, const uint8_t type)
{
    Effects_InitSparks();
    Bullets_Init();
    Score_Init();
    memset(&fake_Performance, 0, sizeof(fake_Performance));
    TestPalette_Zero();
    Draw_ChargerInit();
    Background_Init();
    Text_InitRam();
    memset(&fake_Rng, 0, sizeof(fake_Rng));
    memset(fixture, 0, sizeof(*fixture));
    Player_Init();
    Arena_Init(&fixture->arena, "Bomb controller", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Draw_ClipReset();
    fixture->assets.shot_type = type;
    fixture->assets.illustration = (PI_IMAGE) {
        .width = 8,
        .height = 1,
        .pixels = fixture->pixels,
    };
    memset(fixture->assets.particles, 0xff, sizeof(fixture->assets.particles));
    memset(fixture->tail, 0x80, sizeof(fixture->tail));
    Palette_SetToneQuiet(100);
    TestPalette_FillColors(87);
    fake_Score.bombs = 3;
    fixture->pages = (PLAYFIELD_PAGES) { 0, 1, 0 };
    fixture->slowdown = 1;
    Background_SetMode(TILE_IMAGES);
    fixture->transition_tail = fixture->tail;
    Bomb_Init();
    TestSound_Init(&fixture->sound);
    fixture->pcm = UINT64_C(14695981039346656037);
}

static void M_Activate(FIXTURE *const fixture)
{
    Bomb_Activate(fixture->pages);
    Audio_UpdateEffects();
    fixture->pcm = TestSound_Hash(&fixture->sound, fixture->pcm);
}

static void M_Update(FIXTURE *const fixture)
{
    Bomb_Update(
        fixture->pages, &fixture->assets, &fixture->slowdown, fixture->reduce,
        fixture->transition_tail, fixture->fix_transition_overread);
    Audio_UpdateEffects();
    fixture->pcm = TestSound_Hash(&fixture->sound, fixture->pcm);
}

static void M_Free(FIXTURE *const fixture, const uint64_t expected)
{
    CHECK(fixture->pcm == expected);
    TestSound_Free(&fixture->sound);
    Arena_Free(&fixture->arena);
}

TEST(transition_fix_preserves_complete_animation_state_and_random_stream)
{
    BOMB_SNAPSHOT *const expected = Mem_AllocZ(256 * sizeof(*expected));
    for (uint8_t type = 0; type < 3; type++) {
        size_t expected_ticks = 0;
        for (size_t fixed = 0; fixed < 2; fixed++) {
            FIXTURE fixture;
            M_Init(&fixture, type);
            fixture.fix_transition_overread = fixed != 0;
            if (fixed != 0) {
                fixture.transition_tail = nullptr;
            }
            M_Activate(&fixture);
            size_t ticks = 0;
            while (g_Bomb->active != 0 && ticks < 256) {
                Bomb_Invalidate(fixture.pages, &fixture.assets);
                M_Update(&fixture);
                BOMB_SNAPSHOT observed = {};
                observed.bomb = *g_Bomb;
                observed.player = *g_Player;
                observed.random = fake_Rng;
                observed.sparks = *g_Sparks;
                observed.score = *g_Score;
                observed.performance = fake_Performance;
                observed.palette = *g_Palette;
                observed.slowdown = fixture.slowdown;
                observed.pcm = fixture.pcm;
                if (fixed == 0) {
                    expected[ticks] = observed;
                } else {
                    CHECK(ticks < expected_ticks);
                    const BOMB_SNAPSHOT *const before = &expected[ticks];
                    CHECK(
                        memcmp(
                            &observed.bomb, &before->bomb,
                            sizeof(observed.bomb))
                        == 0);
                    CHECK(
                        memcmp(
                            &observed.player, &before->player,
                            sizeof(observed.player))
                        == 0);
                    CHECK(
                        memcmp(
                            &observed.random, &before->random,
                            sizeof(observed.random))
                        == 0);
                    CHECK(
                        memcmp(
                            &observed.sparks, &before->sparks,
                            sizeof(observed.sparks))
                        == 0);
                    CHECK(
                        memcmp(
                            &observed.score, &before->score,
                            sizeof(observed.score))
                        == 0);
                    CHECK(
                        memcmp(
                            &observed.performance, &before->performance,
                            sizeof(observed.performance))
                        == 0);
                    CHECK(
                        memcmp(
                            &observed.palette, &before->palette,
                            sizeof(observed.palette))
                        == 0);
                    CHECK_EQ_INT(observed.slowdown, before->slowdown);
                    CHECK(observed.pcm == before->pcm);
                }
                fixture.pages.front = fixture.pages.back;
                fixture.pages.back ^= 1;
                Video_AccessPage(fixture.pages.back);
                ticks++;
            }
            CHECK_EQ_INT(ticks, type == 2 ? 162 : 190);
            CHECK_EQ_INT(g_Bomb->active, 0);
            if (fixed == 0) {
                expected_ticks = ticks;
            } else {
                CHECK_EQ_INT(ticks, expected_ticks);
            }
            const uint64_t pcm[] = { UINT64_C(10798969055977867667),
                                     UINT64_C(8096685574658686219),
                                     UINT64_C(15346402011301579193) };
            M_Free(&fixture, pcm[type]);
        }
    }
    Mem_Free(expected);
}
