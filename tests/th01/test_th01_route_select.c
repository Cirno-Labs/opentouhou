#include "tests/test.h"
#include "tests/test_strings.h"
#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/program.h"
#include "tests/th01/fakes/scene.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_wait.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/route_select.h"
#include "th01/display/draw.h"
#include "th01/input.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/scenes/route_select.h"
#include "th01/shot_pool.h"
#include "th01/stage_objects.h"
#include "th01/strings.h"

#include "core/base/arena.h"
#include "core/io/reader.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    FONTS_TEXT font;
    PTN stage;
    STAGE_GROUP cache[3];
    ROUTE_SELECT_ASSETS assets;
} FIXTURE;

static void M_Setup(FIXTURE *const f, ARENA *const arena)
{
    *f = (FIXTURE) {};
    Fake_Reset();
    Th01Test_ResetWorld();
    Input_Clear();
    Video_Init(Arena_Allocator(arena));
    memset(g_Video->pages[0], 4, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    Colors_SetGray(3);
    TEXT_GLYPH glyphs[96] = {};
    for (uint32_t i = 0; i < 90; i++) {
        glyphs[i].code_point = 0xff01 + i;
    }
    const uint32_t others[] = {
        0x3000, 0x9b54, 0x754c, 0x3078, 0x5730, 0x7344,
    };
    for (int32_t i = 0; i < 6; i++) {
        glyphs[90 + i].code_point = others[i];
    }
    for (int32_t i = 0; i < 96; i++) {
        TEXT_GLYPH *const glyph = &glyphs[i];
        glyph->width = 16;
        for (uint32_t y = 0; y < 16; y++) {
            const uint32_t bits = (glyph->code_point * 73 + y * 317)
                ^ (glyph->code_point >> (y % 3));
            glyph->rows[y] = glyph->code_point == 0x3000 ? 0 : (uint16_t)bits;
        }
    }
    CHECK(Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 96, Arena_Allocator(arena), &f->font)));
    f->stage = (PTN) { .count = 4, .pixels = Arena_Alloc(arena, 4096) };
    memset(f->stage.pixels, PTN_TRANSPARENT, 4096);
    f->stage.pixels[3 * 1024] = 7;
    f->stage.pixels[3 * 1024 + 1] = 3;
    for (uint8_t id = 0; id < 3; id++) {
        uint8_t bytes[22 + 5 * 250] = {};
        bytes[22] = (uint8_t)(8 >> id);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
        CHECK(Result_Ignore(StageAssets_LoadGroupReader(
            &reader, id, Arena_Allocator(arena), &f->cache[id])));
        Reader_Close(&reader);
    }
    StageObjects_ActivateGroup(&f->cache[0]);
    TestSession_Edit()->route = 1;
    f->assets = (ROUTE_SELECT_ASSETS) {
        &f->font,
        &f->stage,
        &f->cache[1],
        &f->cache[2],
    };
    CHECK(Result_Ignore(RouteSelectAssets_Validate(&f->assets)));
    GAMEPLAY_ASSETS *const gameplay = &fake_Assets.gameplay;
    gameplay->route_font = f->font;
    gameplay->boss_stage = f->stage;
    gameplay->groups[1] = f->cache[1];
    gameplay->groups[2] = f->cache[2];
    StageObjects_Prepare(Arena_Allocator(arena));
}

// Begins the scene over gameplay with raw held; returns whether it closed.
static bool M_Start(const INPUT_SAMPLE *const raw)
{
    Input_Store(raw);
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    CHECK(Result_Ignore(g_SceneRouteSelect.begin(SCENE_GAMEPLAY)));
    return fake_Scene.event == SCENE_EVENT_DONE;
}

// Runs one update of the scene with raw held; returns whether it closed.
static bool M_Resume(const INPUT_SAMPLE *const raw)
{
    Input_Store(raw);
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    g_SceneRouteSelect.update();
    return fake_Scene.event == SCENE_EVENT_DONE;
}

// Returns the highlighted route, read from the label colors.
static uint8_t M_Selection(void)
{
    return g_Colors->saved.colors[1][0] == 15 ? 0 : 1;
}

// Returns the id of the active stage group, read from the card its first
// stage places (each test group puts one at id * 32).
static int16_t M_ActiveGroup(const FIXTURE *const f)
{
    StageObjects_BeginGroupStage(0, true, &f->stage);
    CHECK_EQ_INT(g_StageObjects->card_count, 1);
    return g_StageObjects->cards[0].left / 32;
}

static bool M_Poll(FIXTURE *const f, const INPUT_SAMPLE raw)
{
    for (int32_t i = 0; i < 5; i++) {
        Wait_VSync();
    }
    return M_Resume(&raw);
}

TEST(held_confirmation_waits_then_activates_real_cached_scene)
{
    ARENA arena;
    Arena_Create(&arena, "route", 2 * 1024 * 1024);
    FIXTURE f;
    M_Setup(&f, &arena);
    const INPUT_SAMPLE held = {
        .left = true,
        .right = true,
        .shot = true,
        .ok = true,
    };
    Input_SenseGame(&held, false);
    CHECK(g_Input->shot && g_Input->ok && g_Input->bomb);
    for (int32_t i = 0; i < 72; i++) {
        Input_AdvanceBombFrame();
    }
    Wait_BeginApplication();
    CHECK(Result_Ignore(g_SceneRouteSelect.init()));
    const INPUT_SAMPLE raw = { .shot = true };
    CHECK(!M_Start(&raw));
    CHECK(!g_Input->shot && !g_Input->ok && !g_Input->bomb);
    CHECK_EQ_INT(g_Input->bomb_frame, 72);
    CHECK_EQ_INT(g_Video->pages[0][250 * VIDEO_WIDTH + 128], 7);
    CHECK_EQ_INT(g_Video->pages[1][250 * VIDEO_WIDTH + 128], 4);
    CHECK_EQ_INT(g_Colors->saved.colors[1][0], 15);
    CHECK_EQ_INT(g_Colors->saved.colors[3][0], 9);
    CHECK_EQ_INT(g_Colors->saved.colors[4][0], 0);
    CHECK_EQ_INT(g_Session->route, 1);
    CHECK(!M_Resume(&raw));
    CHECK_EQ_INT(M_Selection(), 0);
    CHECK_EQ_INT(g_Session->route, 1);
    for (int32_t i = 0; i < 49; i++) {
        Wait_VSync();
    }
    CHECK(!M_Resume(&raw));
    Wait_VSync();
    CHECK(M_Resume(&raw));
    CHECK_EQ_INT(g_Session->route, 0);
    CHECK(g_Stage->cleared && g_Player->is_hit);
    CHECK(M_Resume(&raw));
    CHECK_EQ_INT(M_ActiveGroup(&f), 1);
    Arena_Free(&arena);
}

TEST(dual_direction_toggles_once_and_holds_do_not_repeat)
{
    ARENA arena;
    Arena_Create(&arena, "route", 2 * 1024 * 1024);
    FIXTURE f;
    M_Setup(&f, &arena);
    Wait_BeginApplication();
    Th01Test_SetVSync(50, g_WaitVSync->count2);
    CHECK(Result_Ignore(g_SceneRouteSelect.init()));
    const INPUT_SAMPLE both = { .up = true, .down = true };
    CHECK(!M_Start(&both));
    CHECK_EQ_INT(M_Selection(), 1);
    CHECK_EQ_INT(g_Video->pages[0][250 * VIDEO_WIDTH + 128], 4);
    CHECK_EQ_INT(g_Video->pages[0][300 * VIDEO_WIDTH + 128], 7);
    CHECK_EQ_INT(g_Colors->saved.colors[1][0], 9);
    CHECK_EQ_INT(g_Colors->saved.colors[3][0], 15);
    CHECK(!M_Poll(&f, both));
    CHECK_EQ_INT(M_Selection(), 1);
    CHECK(!M_Poll(&f, (INPUT_SAMPLE) { .down = true }));
    CHECK_EQ_INT(M_Selection(), 1);
    CHECK(!M_Poll(&f, both));
    CHECK_EQ_INT(M_Selection(), 0);
    CHECK(M_Poll(&f, (INPUT_SAMPLE) { .up = true, .down = true, .ok = true }));
    CHECK_EQ_INT(g_Session->route, 0);
    Arena_Free(&arena);
}

TEST(transparent_scaled_spaces_preserve_backdrop)
{
    ARENA arena;
    Arena_Create(&arena, "route", 2 * 1024 * 1024);
    FIXTURE f;
    M_Setup(&f, &arena);
    Wait_BeginApplication();
    CHECK(Result_Ignore(g_SceneRouteSelect.init()));
    const INPUT_SAMPLE raw = {};
    CHECK(!M_Start(&raw));
    const TEXT_GLYPH *const r = FontAssets_FindGlyph(&f.font, 0xff32);
    for (int32_t y = 0; y < 32; y++) {
        for (int32_t x = 0; x < 32; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][(64 + y) * VIDEO_WIDTH + 64 + x],
                (r->rows[y / 2] & (0x8000u >> (x / 2))) != 0 ? 7 : 4);
            CHECK_EQ_INT(
                g_Video->pages[0][(64 + y) * VIDEO_WIDTH + 224 + x], 4);
        }
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK(!g_Stage->cleared && !g_Player->is_hit);
    Arena_Free(&arena);
}

TEST(lines_double_as_wide_as_their_measured_text)
{
    ARENA arena;
    Arena_Create(&arena, "route", 2 * 1024 * 1024);
    FIXTURE f;
    M_Setup(&f, &arena);
    // Two halfwidth cells and a fullwidth one: 32 pixels, where counting
    // three bytes a cell gives 16.
    TestStrings_Load("[strings]\nROUTE_SELECT_MAKAI = ABＣ\n");
    Wait_BeginApplication();
    CHECK(Result_Ignore(g_SceneRouteSelect.init()));
    const INPUT_SAMPLE raw = {};
    CHECK(!M_Start(&raw));
    TestStrings_Load(nullptr);
    const TEXT_GLYPH *const c = FontAssets_FindGlyph(&f.font, 0xff23);
    for (int32_t y = 0; y < 32; y++) {
        for (int32_t x = 0; x < 32; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][(250 + y) * VIDEO_WIDTH + 288 + x],
                (c->rows[y / 2] & (0x8000u >> (x / 2))) != 0 ? 1 : 4);
        }
    }
    Arena_Free(&arena);
}

TEST(input_side_effects_and_asset_validation_remain_real)
{
    ARENA arena;
    Arena_Create(&arena, "route", 2 * 1024 * 1024);
    FIXTURE f;
    M_Setup(&f, &arena);
    ROUTE_SELECT_ASSETS bad = f.assets;
    bad.makai = &f.cache[2];
    CHECK(!Result_Ignore(RouteSelectAssets_Validate(&bad)));
    bad = f.assets;
    const FONTS_TEXT missing = {};
    bad.font = &missing;
    CHECK(!Result_Ignore(RouteSelectAssets_Validate(&bad)));
    Wait_BeginApplication();
    Th01Test_SetVSync(50, g_WaitVSync->count2);
    CHECK(Result_Ignore(g_SceneRouteSelect.init()));
    const INPUT_SAMPLE pause = { .cancel = true };
    CHECK(!M_Start(&pause));
    CHECK(g_Input->paused);
    CHECK(M_Poll(&f, (INPUT_SAMPLE) { .shot = true, .ok = true }));
    CHECK(g_Stage->cleared && g_Player->is_hit);
    Arena_Free(&arena);
}
