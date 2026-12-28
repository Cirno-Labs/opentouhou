#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_sprites.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/stage.h"
#include "th01/stage_bonus.h"
#include "th01/stage_objects.h"
#include "th01/stage_timer.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "pc98/vsync.h"
#include "pc98/zun/random.h"

#include <string.h>

// Makes count frames ready for the next wait.
static void M_Ready(const int32_t count)
{
    Wait_ResetFrame();
    for (int32_t i = 0; i < count; i++) {
        Wait_VSync();
    }
}

// Starts stage 0 (1000 frames), then extends and ticks the timer to
// time, which must be even and at most 65400.
static void M_Timer(const uint16_t time)
{
    TestSession_Edit()->stage_id = 0;
    StageTimer_Redraw(
        false, false, 0, g_Player->remaining_bombs, g_Score->value,
        g_Score->combo);
    while (g_StageTimer->time < time) {
        StageTimer_ExtendAndPut();
    }
    while (g_StageTimer->time > time) {
        CHECK(StageTimer_TickAndPut());
    }
}

// Raises the maximum combo to count by flipping one card count times.
static void M_MaximumCombo(const ALLOCATOR *const a, const int32_t count)
{
    STAGE_DATA_STAGE *const layouts =
        Allocator_AllocZ(a, 5 * sizeof(STAGE_DATA_STAGE));
    layouts[0].cells[2][3].card = true;
    const STAGE_DATA data = { .stages = layouts };
    const PTN sprites = {
        .count = 34,
        .pixels = Allocator_AllocZ(a, 34 * 1024),
    };
    StageObjects_Prepare(a);
    Orb_Teleport(96, 128);
    for (int32_t i = 0; i < count; i++) {
        Th01Test_BeginStage(&data, 0, true, &sprites);
        Stage_HitTestCards();
    }
    StageObjects_Clear();
    ItemPool_Init();
    CHECK_EQ_INT(g_Score->maximum_combo, count);
}

typedef struct {
    STAGE_BONUS_ASSETS assets;
    GRF mask;
    PTN sprites;
    FONTS_TEXT font;
} FIXTURE;

static void M_Init(FIXTURE *const f, const ALLOCATOR *const a)
{
    Th01Test_ResetWorld();
    Input_Clear();
    StageTimer_Init();
    Video_Init(a);
    Hud_Init(a);
    TEXT_GLYPH glyphs[96] = {
        { .code_point = ' ', .width = 8 },
        { .code_point = 0x3000, .width = 16 },
    };
    for (uint32_t i = 0; i < 94; i++) {
        glyphs[i + 2].code_point = 0xff01 + i;
        glyphs[i + 2].width = 16;
        for (int32_t row = 0; row < 16; row++) {
            glyphs[i + 2].rows[row] = 0x8000;
        }
    }
    CHECK(Result_Ignore(FontAssets_LoadGlyphs(glyphs, 96, a, &f->font)));
    f->sprites = (PTN) { .count = 1, .pixels = Allocator_Alloc(a, 1024) };
    memset(f->sprites.pixels, 3, 1024);
    f->mask.coverage = Allocator_AllocZ(a, 640 * 66);
    Hud_Load(&f->mask, &f->sprites, &f->font);
    memset(
        TestSession_Edit()->bonus_per_stage, 0,
        sizeof(g_Session->bonus_per_stage));
    CHECK(Result_Ignore(StageBonus_ValidateAssets(&f->assets, &f->font)));
    memset(f->assets.box, 0xff, sizeof(f->assets.box));
    Extend_Reset(0);
}

TEST(stage_box_exact_rows_score_hud_extend_and_release_wait)
{
    ARENA arena;
    Arena_Create(&arena, "bonus stage", 2 * 1024 * 1024);
    FIXTURE f = {};
    Th01Test_ResetWorld();
    M_Init(&f, Arena_Allocator(&arena));
    M_MaximumCombo(Arena_Allocator(&arena), 3);
    Score_Set(393000);
    M_Timer(100);
    TestSession_Edit()->lives = 1;
    Player_SetBombs(3);
    Input_DisableBomb(97);
    memset(g_Video->pages[0], 5, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    COLORS stage;
    memset(&stage, 11, sizeof(stage));
    Colors_SetStage(&stage);
    Video_AccessPage(1);
    Wait_BeginApplication();
    INPUT_SAMPLE raw = {};
    CHECK(!StageBonus_Begin(&f.assets, &f.font, 4, &raw));
    CHECK_EQ_INT(Th01Test_Pixel(1, 32, 180), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 32, 180), 5);
    CHECK_EQ_INT(Th01Test_Pixel(1, 32, 179), 6);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Colors->saved.colors[0][0], 11);
    static uint8_t frozen[VIDEO_PAGE_SIZE];
    for (int32_t delay = 0; delay < 24; delay++) {
        const uint32_t score = g_Score->value;
        memcpy(frozen, g_Video->pages[1], VIDEO_PAGE_SIZE);
        CHECK(!StageBonus_Resume(&f.assets, &f.font, &raw));
        CHECK_EQ_INT(g_Score->value, score);
        CHECK(memcmp(frozen, g_Video->pages[1], VIDEO_PAGE_SIZE) == 0);
        M_Ready(1);
        CHECK(!StageBonus_Resume(&f.assets, &f.font, &raw));
    }
    CHECK_EQ_INT(g_Score->value, 410000);
    CHECK_EQ_INT(g_Session->bonus_per_stage[3], 17000);
    CHECK_EQ_INT(g_Session->high_score, 410000);
    CHECK_EQ_INT(g_PelletPool->speed, 1);
    CHECK_EQ_INT(Th01Test_Pixel(1, 32, 41), 0);
    CHECK_EQ_INT(Th01Test_Pixel(1, 32, 319), 0);
    CHECK_EQ_INT(Th01Test_Pixel(1, 32, 40), 6);
    CHECK_EQ_INT(Th01Test_Pixel(1, 32, 320), 6);
    CHECK_EQ_INT(Th01Test_Pixel(1, 64, 80), 10);
    CHECK_EQ_INT(Th01Test_Pixel(1, 256, 128), 7);
    CHECK_EQ_INT(Th01Test_Pixel(0, 64, 80), 5);
    CHECK(!StageBonus_Resume(&f.assets, &f.font, &raw));
    raw.shot = true;
    CHECK(!StageBonus_Resume(&f.assets, &f.font, &raw));
    CHECK_EQ_INT(g_Input->shot_presses, 1);
    raw.shot = false;
    CHECK(StageBonus_Resume(&f.assets, &f.font, &raw));
    CHECK_EQ_INT(g_Input->bomb_frame, 0);
    CHECK(StageBonus_Resume(&f.assets, &f.font, &raw));
    Arena_Free(&arena);
}

TEST(stage_wrap_clamp_and_pending_bonus_accumulator)
{
    ARENA arena;
    Arena_Create(&arena, "bonus wraps", 2 * 1024 * 1024);
    FIXTURE f = {};
    Th01Test_ResetWorld();
    M_Init(&f, Arena_Allocator(&arena));
    TestSession_Edit()->lives = 6;
    M_MaximumCombo(Arena_Allocator(&arena), 100);
    Score_Set(UINT32_MAX - 1000);
    M_Timer(20000);
    Wait_BeginApplication();
    M_Ready(100);
    const INPUT_SAMPLE raw = { .ok = true };
    CHECK(!StageBonus_Begin(&f.assets, &f.font, 19, &raw));
    for (int32_t i = 0; i < 24; i++) {
        M_Ready(1);
        CHECK(!StageBonus_Resume(&f.assets, &f.font, &raw));
    }
    // Signed timer product wraps to -5536; combo clamps to 6553.
    const uint32_t expected = (uint32_t)(-5536 * 10) + 65530 + 12000 + 36000;
    CHECK_EQ_INT((uint32_t)g_Session->bonus_per_stage[3], expected);
    CHECK_EQ_INT(g_Score->value, UINT32_MAX - 1000 + expected);
    CHECK_EQ_INT(g_Input->bomb_frame, 0);
    INPUT_SAMPLE released = {};
    CHECK(StageBonus_Resume(&f.assets, &f.font, &released));
    Arena_Free(&arena);
}

typedef struct {
    FIXTURE common;
    STAGE_BONUS_TOTAL_ASSETS assets;
} TOTAL_FIXTURE;

static void M_InitTotal(TOTAL_FIXTURE *const f, const ALLOCATOR *const a)
{
    M_Init(&f->common, a);
    f->assets.background = (PI_IMAGE) {
        .pixels = Allocator_Alloc(a, VIDEO_PAGE_SIZE),
        .width = VIDEO_WIDTH,
        .height = VIDEO_HEIGHT,
        .has_palette = true,
    };
    memset(f->assets.background.pixels, 14, VIDEO_PAGE_SIZE);
    memset(&f->assets.palette, 13, sizeof(COLORS));
    f->assets.numerals =
        (PTN) { .count = 13, .pixels = Allocator_Alloc(a, 13 * 1024) };
    for (int32_t i = 0; i < 13; i++) {
        for (int32_t y = 0; y < 32; y++) {
            for (int32_t x = 0; x < 32; x++) {
                const int32_t quarter = y / 16 * 2 + x / 16;
                const int32_t digit = i < 10 ? i : (i - 10) * 4 + quarter;
                f->assets.numerals.pixels[i * 1024 + y * 32 + x] =
                    digit < 10 ? (uint8_t)digit : 15;
            }
        }
    }
    memset(
        TestSession_Edit()->continues_per_group, 0,
        sizeof(g_Session->continues_per_group));
    TestSession_Edit()->continues_total = 0;
}

// Starts a stage 5 total and runs it to the first scan of its row
// transition, which finds no row to shift yet.
static void M_StartTransition(TOTAL_FIXTURE *const f, INPUT_SAMPLE *const raw)
{
    Wait_BeginApplication();
    CHECK(!StageBonus_BeginTotal(&f->assets, 5, raw, 0));
    M_Ready(50);
    CHECK(!StageBonus_ResumeTotal(&f->assets, raw, 0));
}

TEST(rowshift_preserves_pixel_order_and_source)
{
    ARENA arena;
    Arena_Create(&arena, "bonus", 2 * 1024 * 1024);
    TOTAL_FIXTURE f = {};
    M_InitTotal(&f, Arena_Allocator(&arena));
    for (int32_t y = 0; y < 2; y++) {
        for (int32_t x = 0; x < VIDEO_WIDTH; x++) {
            g_Video->pages[0][y * VIDEO_WIDTH + x] = (uint8_t)(x % 15);
            f.assets.background.pixels[y * VIDEO_WIDTH + x] =
                (uint8_t)(x / 32 % 16);
        }
    }
    INPUT_SAMPLE raw = {};
    M_StartTransition(&f, &raw);
    for (uint16_t step = 0; step < 20; step++) {
        M_Ready(2);
        CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, 0));
        for (uint16_t y = 0; y < 2; y++) {
            const int32_t inserted = (step + 1) * 32;
            for (int32_t x = 0; x < VIDEO_WIDTH; x++) {
                const int32_t old_x = y == 0 ? x + inserted : x - inserted;
                const int32_t new_x = y == 0 //
                    ? x - VIDEO_WIDTH + inserted
                    : x + VIDEO_WIDTH - inserted;
                const uint8_t expected = old_x >= 0 && old_x < VIDEO_WIDTH
                    ? (uint8_t)(old_x % 15)
                    : (uint8_t)(new_x / 32 % 16);
                CHECK_EQ_INT(Th01Test_Pixel(0, x, y), expected);
                CHECK_EQ_INT(Th01Test_Pixel(1, x, y), x / 32 % 16);
            }
        }
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}

TEST(row_transition_empty_scan_fades_and_final_delay)
{
    ARENA arena;
    Arena_Create(&arena, "bonus", 2 * 1024 * 1024);
    TOTAL_FIXTURE f = {};
    M_InitTotal(&f, Arena_Allocator(&arena));
    memset(g_Video->pages[0], 3, VIDEO_PAGE_SIZE);
    Colors_Set(&(const COLORS) {});
    INPUT_SAMPLE raw = {};
    M_StartTransition(&f, &raw);
    CHECK_EQ_INT(Th01Test_Pixel(0, 639, 0), 3);
    static uint8_t frozen[VIDEO_PAGE_SIZE];
    for (int32_t step = 0; step < 70; step++) {
        memcpy(frozen, g_Video->pages[0], VIDEO_PAGE_SIZE);
        CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, 0));
        CHECK(memcmp(frozen, g_Video->pages[0], VIDEO_PAGE_SIZE) == 0);
        M_Ready(2);
        CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, 0));
        // The stage numerals follow the transition's last delay.
        CHECK((Th01Test_Pixel(0, 224, 14) == 0) == (step == 69));
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
    }
    const size_t below_numerals = 46 * VIDEO_WIDTH;
    CHECK(
        memcmp(
            g_Video->pages[0] + below_numerals,
            g_Video->pages[1] + below_numerals,
            VIDEO_PAGE_SIZE - below_numerals)
        == 0);
    CHECK_EQ_INT(g_Colors->saved.colors[0][0], 13);
    Arena_Free(&arena);
}

TEST(total_resets_transfers_animates_awards_and_records_continues)
{
    ARENA arena;
    Arena_Create(&arena, "bonus total", 2 * 1024 * 1024);
    TOTAL_FIXTURE f = {};
    M_InitTotal(&f, Arena_Allocator(&arena));
    M_Timer(320);
    M_MaximumCombo(Arena_Allocator(&arena), 7);
    Score_Set(390000);
    TestSession_Edit()->lives = 2;
    Player_SetBombs(3);
    Input_DisableBomb(123);
    TestSession_Edit()->continues_total = 65539;
    CHECK(ShotPool_Add(100, 100));
    PelletPool_AddGroup(DIFFICULTY_NORMAL, 100, 100, PELLET_GROUP_SINGLE, 48);
    memset(g_Video->pages[0], 5, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    Wait_BeginApplication();
    INPUT_SAMPLE raw = {};
    CHECK(!StageBonus_BeginTotal(&f.assets, 5, &raw, 0));
    CHECK(!g_ShotPool->slots[0].moving);
    for (int32_t i = 0; i < PELLETS_COUNT; i++) {
        CHECK(!g_PelletPool->slots[i].moving);
    }
    CHECK_EQ_INT(Th01Test_Pixel(1, 0, 0), 6);
    M_Ready(50);
    CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, 0));
    CHECK_EQ_INT(Th01Test_Pixel(1, 0, 0), 14);
    CHECK_EQ_INT(g_Colors->resource.colors[0][0], 13);
    for (int32_t i = 0; i < 70; i++) {
        M_Ready(2);
        CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, 0));
    }
    CHECK_EQ_INT(Th01Test_Pixel(0, 224, 14), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 256, 14), 5);
    CHECK_EQ_INT(g_Colors->saved.colors[0][0], 13);
    M_Ready(30);
    CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, 0));
    CHECK_EQ_INT(g_Score->value, 390000);
    // The sum goes on the screen and into the score at the last metric;
    // ok held keeps the total open.
    raw.ok = true;
    VSYNC_CLOCK clock = {};
    int32_t ticks = 0;
    static uint8_t frozen[VIDEO_PAGE_SIZE];
    while (g_Session->continues_per_group[0] == 0 && ticks < 1000) {
        memcpy(frozen, g_Video->pages[0], VIDEO_PAGE_SIZE);
        CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, (uint64_t)ticks));
        CHECK(memcmp(frozen, g_Video->pages[0], VIDEO_PAGE_SIZE) == 0);
        ticks++;
        if (VSync_Advance(&clock)) {
            Wait_VSync();
        }
        CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, (uint64_t)ticks));
    }
    CHECK(ticks < 1000);
    CHECK_EQ_INT(g_Score->value, 486000);
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK_EQ_INT(g_Session->bonus_per_stage[0], 0);
    CHECK_EQ_INT(g_Session->continues_per_group[0], 3);
    CHECK_EQ_INT(g_Input->bomb_frame, 123);
    const int16_t sum_digits[] = { 0, 9, 6, 0, 0, 0 };
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(Th01Test_Pixel(0, 208 + i * 16, 196), sum_digits[i]);
        CHECK_EQ_INT(Th01Test_Pixel(1, 208 + i * 16, 196), 14);
    }
    CHECK(!StageBonus_ResumeTotal(&f.assets, &raw, (uint64_t)ticks));
    raw.ok = false;
    CHECK(StageBonus_ResumeTotal(&f.assets, &raw, (uint64_t)ticks));
    CHECK(StageBonus_ResumeTotal(&f.assets, &raw, (uint64_t)ticks));
    Arena_Free(&arena);
}

// Runs a total for stage_number to its end, tapping ok every other
// frame to confirm.
static void M_RunTotal(TOTAL_FIXTURE *const f, const int16_t stage_number)
{
    INPUT_SAMPLE raw = {};
    Wait_BeginApplication();
    uint64_t tick = 0;
    bool done = StageBonus_BeginTotal(&f->assets, stage_number, &raw, tick);
    while (!done && tick < 10000) {
        tick++;
        raw.ok = tick % 2 == 0;
        Wait_VSync();
        done = StageBonus_ResumeTotal(&f->assets, &raw, tick);
    }
    CHECK(done);
}

TEST(total_metric_widths_clamp_after_wrapping_and_sum_wraps)
{
    ARENA arena;
    Arena_Create(&arena, "bonus metric widths", 4 * 1024 * 1024);
    TOTAL_FIXTURE f = {};
    M_InitTotal(&f, Arena_Allocator(&arena));
    // Timer 13108 * 5 wraps to 4 (40); combo 200 * 200 wraps to -25536
    // (-255360, not clamped); stage 5 gives 50000. The sum wraps the
    // score.
    M_Timer(13108);
    M_MaximumCombo(Arena_Allocator(&arena), 200);
    TestSession_Edit()->lives = 0;
    Player_SetBombs(0);
    Score_Set(UINT32_MAX - 100);
    M_RunTotal(&f, 5);
    CHECK_EQ_INT(g_Score->value, UINT32_MAX - 100 + 40 - 255360 + 50000);
    // Timer 65400 * 5 wraps to 64856, which clamps to 6553 (65530).
    M_Timer(65400);
    Score_Set(0);
    M_RunTotal(&f, 5);
    CHECK_EQ_INT(g_Score->value, (uint32_t)(65530 - 255360 + 50000));
    Arena_Free(&arena);
}

TEST(resource_validation_rejects_missing_inputs)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    STAGE_BONUS_ASSETS *stage = nullptr;
    CHECK(!Result_Ignore(StageBonus_LoadAssets(vfs, nullptr, &stage)));
    CHECK(stage == nullptr);
    Vfs_Destroy(vfs);
    CHECK(!Result_Ignore(StageBonus_ValidateAssets(nullptr, nullptr)));
}

TEST(loads_the_stage_box_from_the_built_in_sheet)
{
    VFS *const vfs = Th01Test_Sprites();
    STAGE_BONUS_ASSETS *stage = nullptr;
    CHECK(IS_OK(StageBonus_LoadAssets(vfs, &g_HeapAllocator, &stage)));
    const uint8_t box[4] = { 0xee, 0xff, 0xbb, 0xff };
    CHECK(memcmp(stage->box, box, sizeof(box)) == 0);
    Mem_Free(stage);
    Vfs_Destroy(vfs);
}
