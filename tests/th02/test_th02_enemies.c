#include "tests/test.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/random.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/th02_sound.h"
#include "th02/background.h"
#include "th02/bullets.h"
#include "th02/effects.h"
#include "th02/enemies.h"
#include "th02/items.h"
#include "th02/player.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

typedef struct {
    uint8_t rank;
    uint8_t bomb_frame_mask;
    PLAYFIELD_PAGES pages;
    uint8_t scrolled;
    uint32_t frame;
    STAGE_DATA data;
    STAGE_FORMATION formations[2];
    STAGE_SCRIPT scripts[2];
    STAGE_LINE lines[2];

    PATTERN_BANK patterns;
    ARENA arena;
    uint8_t pixels[640];
    TEST_SOUND sound;
} FIXTURE;

static FIXTURE *M_New(void)
{
    Effects_InitSparks();
    Bullets_Init();
    Enemies_Init();
    Items_Init();
    Score_Init();
    memset(&fake_Performance, 0, sizeof(fake_Performance));
    Draw_ChargerInit();
    Background_Init();
    memset(&fake_Rng, 0, sizeof(fake_Rng));
    FIXTURE *const fixture = Mem_AllocZ(sizeof(*fixture));
    Arena_Init(&fixture->arena, "enemy tests", 1024 * 1024);
    TestSound_Init(&fixture->sound);
    Video_Init(Arena_Allocator(&fixture->arena));
    Draw_ClipReset();
    fixture->data = (STAGE_DATA) { .formation_count = 2,
                                   .script_count = 2,
                                   .line_count = 2,
                                   .declared_line_count = 2,
                                   .formations = fixture->formations,
                                   .scripts = fixture->scripts,
                                   .lines = fixture->lines };
    for (size_t i = 0; i < 2; i++) {
        fixture->formations[i] = (STAGE_FORMATION) {
            .pattern = 10, .hp = 10, .score = 100, .script = (uint8_t)i
        };
        fixture->scripts[i].bytes[1] = 255;
        for (size_t j = 0; j < STAGE_DATA_COLUMNS; j++) {
            fixture->lines[i].formations[j] = -1;
        }
    }
    memset(fixture->pixels, 255, 256);
    for (size_t i = 0; i < 20; i++) {
        fixture->patterns.entries[i] =
            (PATTERN) { .size = 0x0420,
                        .data = fixture->pixels,
                        .storage_size = sizeof(fixture->pixels) };
    }
    Player_Init();
    fake_Player.current = (ENTITY_POINT) { 300, 300 };
    fake_Player.position[1] = fake_Player.current;
    Random_Reset();
    Bullets_ResetStage(1, false);
    fixture->pages = (PLAYFIELD_PAGES) { 0, 1, 0 };
    fixture->rank = 1;
    fixture->bomb_frame_mask = 1;
    return fixture;
}

static void M_Free(FIXTURE *const fixture)
{
    Arena_Free(&fixture->arena);
    TestSound_Free(&fixture->sound);
    Mem_Free(fixture);
}

TEST(schedule_uses_exact_row_equality_and_midboss_still_consumes_row)
{
    FIXTURE *const fixture = M_New();
    fixture->lines[0].position = 10;
    fixture->lines[0].formations[0] = 0;
    fixture->lines[0].formations[47] = 1;
    fixture->formations[1].spawn_top = -16;
    fixture->lines[1].position = 9;
    fixture->lines[1].formations[0] = 0;
    Enemies_Spawn(&fixture->data, fixture->pages.back, 11, 0);
    CHECK_EQ_INT(g_Enemies->line, 0);
    Enemies_Spawn(&fixture->data, fixture->pages.back, 10, 0);
    CHECK_EQ_INT(g_Enemies->line, 1);
    CHECK_EQ_INT(g_Enemies->slots[0].position[0].x, 24);
    CHECK_EQ_INT(g_Enemies->slots[1].position[0].x, 400);
    CHECK_EQ_INT(g_Enemies->slots[1].position[0].y, -16);
    CHECK_EQ_INT(g_Enemies->count, 2);
    Enemies_Spawn(&fixture->data, fixture->pages.back, 10, 0);
    CHECK_EQ_INT(g_Enemies->line, 1);
    Enemies_Spawn(&fixture->data, fixture->pages.back, 9, 1);
    CHECK_EQ_INT(g_Enemies->line, 2);
    CHECK_EQ_INT(fake_Rng.cursor, 2);
    M_Free(fixture);
}
