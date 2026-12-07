#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_wait.h"
#include "tests/th01/th01_world.h"
#include "th01/orb.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/shots.h"
#include "th01/stage_objects.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PTN sprites;
    STAGE_DATA_STAGE layouts[5];
    // The video module's pages and display state while the case is idle.
    uint8_t *saved_pages;
    int32_t saved_drawing_page;
    int32_t saved_visible_page;
    GFX_COLOR saved_palette[16];
    int16_t saved_scroll_top;
} CASE;

static void M_SaveVideo(CASE *const state)
{
    memcpy(state->saved_pages, g_Video->pages[0], VIDEO_PAGE_SIZE);
    memcpy(
        state->saved_pages + VIDEO_PAGE_SIZE, g_Video->pages[1],
        VIDEO_PAGE_SIZE);
    state->saved_drawing_page = g_Video->drawing_page;
    state->saved_visible_page = g_Video->visible_page;
    memcpy(state->saved_palette, g_Video->palette, sizeof(g_Video->palette));
    state->saved_scroll_top = g_Video->scroll_top;
}

static void M_LoadVideo(const CASE *const state)
{
    memcpy(g_Video->pages[0], state->saved_pages, VIDEO_PAGE_SIZE);
    memcpy(
        g_Video->pages[1], state->saved_pages + VIDEO_PAGE_SIZE,
        VIDEO_PAGE_SIZE);
    Video_SelectDrawingPage(state->saved_drawing_page);
    Video_SelectVisiblePage(state->saved_visible_page);
    Video_SetPalette(state->saved_palette);
    Video_SetScroll(state->saved_scroll_top);
}

static void M_Init(CASE *const state)
{
    *state = (CASE) {};
    Th01Test_ResetWorld();
    Random_Seed(1);
    Arena_Init(&state->arena, "stage objects", 3 * 1024 * 1024);
    Video_Init(Arena_Allocator(&state->arena));
    state->saved_pages = Arena_Alloc(&state->arena, 2 * VIDEO_PAGE_SIZE);
    state->sprites =
        (PTN) { .count = 34, .pixels = Arena_Alloc(&state->arena, 34 * 1024) };
    memset(state->sprites.pixels, PTN_TRANSPARENT, 34 * 1024);
    for (int32_t image = 0; image < 34; image++) {
        state->sprites.pixels[image * 1024] = image % 15;
    }
    for (int32_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        g_Video->pages[0][i] = 14;
        g_Video->pages[1][i] = i % 13;
    }
    M_SaveVideo(state);
}

static void M_Begin(CASE *const state, const bool first)
{
    const STAGE_DATA data = { .stages = state->layouts };
    StageObjects_Init(
        &data, 0, first, Arena_Allocator(&state->arena), &state->sprites);
}

TEST(boss_returns_before_allocation_rng_or_access)
{
    CASE state;
    M_Init(&state);
    state.layouts[0].cells[0][0].card = true;
    state.layouts[0].cells[0][1].obstacle = STAGE_DATA_BUMPER;
    M_Begin(&state, true);
    CHECK_EQ_INT(g_StageObjects->card_count, 1);
    CHECK_EQ_INT(g_StageObjects->obstacle_count, 1);
    const uint32_t rng = g_Random->seed;
    StageObjects_Init(nullptr, 4, false, nullptr, nullptr);
    CHECK_EQ_INT(g_Random->seed, rng);
    CHECK_EQ_INT(g_StageObjects->card_count, 0);
    CHECK_EQ_INT(g_StageObjects->obstacle_count, 0);
    CHECK(g_StageObjects->entrance_done);
    CHECK(g_StageObjects->backgrounds == nullptr);
    Arena_Free(&state.arena);
    PTN sprites = { .count = 7, .pixels = (uint8_t *)"x" };
    CHECK(IS_OK(StageObjects_ValidateSprites(&sprites, 4)));
    RESULT result = StageObjects_ValidateSprites(&sprites, 0);
    CHECK(!Result_Ignore(result));
}

TEST(enumeration_snapshots_composition_and_copy_pages)
{
    CASE state;
    M_Init(&state);
    state.layouts[0].cells[0][3] = (STAGE_DATA_CELL) {
        .card = true,
        .card_extra_hp = 2,
        .obstacle = STAGE_DATA_BUMPER,
    };
    state.layouts[0].cells[1][0].card = true;
    state.layouts[0].cells[0][1].obstacle = STAGE_DATA_PORTAL;
    Video_SelectDrawingPage(1);
    uint32_t rng = g_Random->seed;
    MasterRng_Next(&rng);
    M_Begin(&state, true);
    CHECK_EQ_INT(g_Random->seed, rng);
    CHECK_EQ_INT(g_StageObjects->card_count, 2);
    CHECK_EQ_INT(g_StageObjects->obstacle_count, 2);
    CHECK_EQ_INT(g_StageObjects->cards[0].left, 96);
    CHECK_EQ_INT(g_StageObjects->cards[0].hp, 2);
    CHECK_EQ_INT(g_StageObjects->cards[1].top, 96);
    CHECK_EQ_INT(g_StageObjects->obstacles[0].left, 32);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].left, 96);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 96, 64), 11);
    CHECK_EQ_INT(Th01Test_Pixel(0, 97, 64), 14);
    for (int32_t slot = 0; slot < 4; slot++) {
        const int32_t left[] = { 96, 0, 32, 96 };
        const int32_t top[] = { 64, 96, 64, 64 };
        for (int32_t y = 0; y < 32; y++) {
            for (int32_t x = 0; x < 32; x++) {
                CHECK_EQ_INT(
                    g_StageObjects->backgrounds[slot * 1024 + y * 32 + x],
                    ((top[slot] + y) * 640 + left[slot] + x) % 13);
            }
        }
    }
    const size_t used = state.arena.used;
    Video_SelectDrawingPage(1);
    StageObjects_PutBackgroundAndObject(&state.sprites, 96, 64, 17, 0);
    CHECK_EQ_INT(Th01Test_Pixel(1, 96, 64), 2);
    CHECK_EQ_INT(Th01Test_Pixel(1, 97, 64), (64 * 640 + 97) % 13);
    CHECK_EQ_INT(Th01Test_Pixel(0, 96, 64), 11);
    StageObjects_PutAllBackgrounds();
    CHECK_EQ_INT(Th01Test_Pixel(1, 96, 64), (64 * 640 + 96) % 13);
    StageObjects_CopyToBackground();
    CHECK_EQ_INT(Th01Test_Pixel(1, 96, 64), 11);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(state.arena.used, used);
    Arena_Free(&state.arena);
}

TEST(entrance_consumes_ready_delays_and_preserves_blocked_polls)
{
    const int32_t counts[] = { 0, 1, 43, 76, 200 };
    const uint16_t raw_counts[] = { 0, 1, 7, 65535 };
    for (int32_t variant = 0; variant < 5; variant++) {
        for (int32_t timing = 0; timing < 4; timing++) {
            CASE state;
            M_Init(&state);
            for (int32_t i = 0; i < counts[variant]; i++) {
                state.layouts[0].cells[i / 20][i % 20].card = true;
                state.layouts[0].cells[i / 20][i % 20].card_extra_hp = i % 4;
            }
            M_Begin(&state, false);
            const size_t used = state.arena.used;
            Wait_BeginApplication();
            Th01Test_SetVSync(raw_counts[timing], 42);
            int32_t edges = 0;
            while (!StageObjects_ResumeEntrance(&state.sprites)
                   && edges < 240) {
                const int32_t total = g_StageObjects->entrance_total;
                CHECK(!StageObjects_ResumeEntrance(&state.sprites));
                CHECK_EQ_INT(g_StageObjects->entrance_total, total);
                Wait_VSync();
                edges++;
            }
            const int32_t delays =
                counts[variant] == 0 ? 0 : counts[variant] + 13;
            CHECK_EQ_INT(
                edges, delays - (delays != 0 && raw_counts[timing] != 0));
            CHECK_EQ_INT(state.arena.used, used);
            CHECK_EQ_INT(g_WaitVSync->count2, 42 + edges);
            CHECK_EQ_INT(
                g_WaitVSync->count1, delays == 0 ? raw_counts[timing] : 0);
            for (int32_t i = 0; i < counts[variant]; i++) {
                const STAGE_CARD *const card = &g_StageObjects->cards[i];
                CHECK_EQ_INT(card->entrance_frame, -1);
                CHECK_EQ_INT(
                    Th01Test_Pixel(0, card->left, card->top),
                    StageObjects_CardImage(card->hp, 0) % 15);
            }
            Arena_Free(&state.arena);
        }
    }
}

TEST(stage_reloads_keep_static_obstacle_history)
{
    CASE state;
    M_Init(&state);
    state.layouts[0].cells[0][0].card = true;
    StageObjects_SetPortalDestination(256, 192);
    StageObjects_EnterPortal(4);
    StageObjects_SetVerticalBarActive(true);
    M_Begin(&state, true);
    CHECK_EQ_INT(g_StageObjects->destination_left, 256);
    CHECK_EQ_INT(g_StageObjects->destination_top, 192);
    CHECK_EQ_INT(g_StageObjects->entered_portal, 4);
    CHECK(g_StageObjects->portal_active);
    CHECK(g_StageObjects->vertical_bar_active);
    StageObjects_Init(nullptr, 4, false, nullptr, nullptr);
    CHECK_EQ_INT(g_StageObjects->card_count, 0);
    CHECK_EQ_INT(g_StageObjects->destination_left, 256);
    CHECK_EQ_INT(g_StageObjects->destination_top, 192);
    CHECK_EQ_INT(g_StageObjects->entered_portal, 4);
    CHECK(g_StageObjects->portal_active);
    CHECK(g_StageObjects->vertical_bar_active);
    Arena_Free(&state.arena);
}

// One stage of a run: the objects, the RNG after them and the pages
// once the entrance is done.
typedef struct {
    STAGE_OBJECTS objects;
    STAGE_CARD cards[200];
    STAGE_OBSTACLE obstacles[200];
    uint8_t *backgrounds;
    uint32_t rng;
    int32_t edges;
    uint8_t *pages;
} STAGE_RUN;

// Compares field by field: the structs have padding that memcmp would read.
static bool M_SameCards(
    const STAGE_CARD *const a, const STAGE_CARD *const b, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (a[i].left != b[i].left || a[i].top != b[i].top
            || a[i].flip_frame != b[i].flip_frame
            || a[i].entrance_frame != b[i].entrance_frame
            || a[i].flag != b[i].flag || a[i].hp != b[i].hp
            || a[i].score != b[i].score) {
            return false;
        }
    }
    return true;
}

static bool M_SameObstacles(
    const STAGE_OBSTACLE *const a, const STAGE_OBSTACLE *const b,
    const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (a[i].left != b[i].left || a[i].top != b[i].top
            || a[i].frame != b[i].frame || a[i].type != b[i].type
            || a[i].turret_flag != b[i].turret_flag) {
            return false;
        }
    }
    return true;
}

// Runs 15 stages over the layouts, from Init or InitPrepared, recording
// each into runs.
static void M_RunStages(
    CASE *const state, const bool prepared, ARENA *const records,
    STAGE_RUN *const runs)
{
    const STAGE_DATA data = { .stages = state->layouts };
    for (int32_t stage = 0; stage < 15; stage++) {
        StageObjects_SetPortalDestination(256, 192);
        if (prepared) {
            StageObjects_InitPrepared(
                &data, (int16_t)stage, stage % 2 == 0, &state->sprites);
        } else {
            StageObjects_Init(
                &data, (int16_t)stage, stage % 2 == 0,
                Arena_Allocator(&state->arena), &state->sprites);
        }
        STAGE_RUN *const run = &runs[stage];
        run->objects = *g_StageObjects;
        run->rng = g_Random->seed;
        const int32_t cards = g_StageObjects->card_count;
        const int32_t obstacles = g_StageObjects->obstacle_count;
        if (cards > 0) {
            memcpy(
                run->cards, g_StageObjects->cards,
                (size_t)cards * sizeof(STAGE_CARD));
        }
        if (obstacles > 0) {
            memcpy(
                run->obstacles, g_StageObjects->obstacles,
                (size_t)obstacles * sizeof(STAGE_OBSTACLE));
        }
        const size_t background_size = (size_t)(cards + obstacles) * 1024;
        run->backgrounds = Arena_Alloc(records, background_size + 1);
        if (background_size > 0) {
            memcpy(
                run->backgrounds, g_StageObjects->backgrounds, background_size);
        }
        Wait_BeginApplication();
        while (!StageObjects_ResumeEntrance(&state->sprites)) {
            Wait_VSync();
            run->edges++;
        }
        run->pages = Arena_Alloc(records, 2 * VIDEO_PAGE_SIZE);
        memcpy(run->pages, g_Video->pages[0], VIDEO_PAGE_SIZE);
        memcpy(
            run->pages + VIDEO_PAGE_SIZE, g_Video->pages[1], VIDEO_PAGE_SIZE);
    }
}

TEST(prepared_storage_matches_allocated_stages_without_growth)
{
    CASE state;
    M_Init(&state);
    for (int32_t stage = 0; stage < 5; stage++) {
        for (int32_t y = 0; y < 10; y++) {
            for (int32_t x = 0; x < 20; x++) {
                state.layouts[stage].cells[y][x] = (STAGE_DATA_CELL) {
                    .card = (x + y + stage) % 3 == 0,
                    .card_extra_hp = (uint8_t)((x + stage) % 4),
                    .obstacle = (x + y) % 5 == 0 //
                        ? STAGE_DATA_PORTAL
                        : STAGE_DATA_OBSTACLE_NONE,
                };
            }
        }
    }
    ARENA records;
    Arena_Init(&records, "stage runs", 40 * 1024 * 1024);
    STAGE_RUN *const allocated = Arena_Alloc(&records, 15 * sizeof(STAGE_RUN));
    STAGE_RUN *const prepared = Arena_Alloc(&records, 15 * sizeof(STAGE_RUN));
    memset(allocated, 0, 15 * sizeof(STAGE_RUN));
    memset(prepared, 0, 15 * sizeof(STAGE_RUN));
    const uint32_t rng = g_Random->seed;
    M_RunStages(&state, false, &records, allocated);

    ARENA storage;
    Arena_Init(&storage, "stage storage", 1024 * 1024);
    StageObjects_Clear();
    M_LoadVideo(&state);
    Random_Seed(rng);
    StageObjects_Prepare(Arena_Allocator(&storage));
    const size_t used = storage.used;
    M_RunStages(&state, true, &records, prepared);
    CHECK_EQ_INT(storage.used, used);

    for (int32_t stage = 0; stage < 15; stage++) {
        const STAGE_RUN *const a = &allocated[stage];
        const STAGE_RUN *const p = &prepared[stage];
        const int32_t cards = a->objects.card_count;
        const int32_t obstacles = a->objects.obstacle_count;
        CHECK_EQ_INT(p->rng, a->rng);
        CHECK_EQ_INT(p->objects.destination_left, 256);
        CHECK_EQ_INT(p->objects.card_count, cards);
        CHECK_EQ_INT(p->objects.obstacle_count, obstacles);
        CHECK_EQ_INT(p->edges, a->edges);
        if (stage % 5 != 4) {
            CHECK(M_SameCards(p->cards, a->cards, cards));
            CHECK(M_SameObstacles(p->obstacles, a->obstacles, obstacles));
            CHECK_EQ_INT(
                memcmp(
                    p->backgrounds, a->backgrounds,
                    (size_t)(cards + obstacles) * 1024),
                0);
        }
        CHECK_EQ_INT(memcmp(p->pages, a->pages, 2 * VIDEO_PAGE_SIZE), 0);
    }
    Arena_Free(&storage);
    Arena_Free(&records);
    Arena_Free(&state.arena);
}
