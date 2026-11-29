#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/fakes/background.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_palette.h"
#include "th02/background.h"
#include "th02/dialogue.h"
#include "th02/display/draw.h"
#include "th02/player.h"
#include "th02/stage.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

typedef struct {
    ARENA arena;

    PATTERN_BANK patterns;
    PALETTE_STATE before_palette;
} FIXTURE;

static void M_Init(FIXTURE *const fixture)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    Stage_Init();
    Text_InitRam();
    memset(fixture, 0, sizeof(*fixture));
    memset(&fake_Player, 0, sizeof(fake_Player));
    Arena_Init(&fixture->arena, "dialogue slide test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    memset(g_Video.pages[0], 15, VIDEO_PAGE_SIZE);
    memset(g_Video.pages[1], 15, VIDEO_PAGE_SIZE);
    Draw_ClipReset();
    memset(&fake_Tram, 0xa5, sizeof(fake_Tram));
    Patterns_Init(&fixture->patterns, &g_HeapAllocator);
    uint8_t pixels[32 * 48];
    memset(pixels, 1, sizeof(pixels));
    CHECK(
        Result_Ignore(Patterns_Put(&fixture->patterns, 0, 32, 48, pixels, 0)));
    memset(pixels, 4, sizeof(pixels));
    for (uint16_t image = 34; image <= 46; image++) {
        if (image <= 38 || image >= 42) {
            CHECK(Result_Ignore(
                Patterns_Put(&fixture->patterns, image, 32, 32, pixels, 0)));
        }
    }
    memset(pixels, 2, sizeof(pixels));
    CHECK(
        Result_Ignore(Patterns_Put(&fixture->patterns, 72, 16, 16, pixels, 0)));
    CHECK(Result_Ignore(Patterns_ConvertTiny(&fixture->patterns, 72)));
    fake_Player.current = (ENTITY_POINT) { 200, 330 };
    fake_Player.option[0] = (ENTITY_POINT) { 180, 350 };
    fake_Player.option[1] = (ENTITY_POINT) { 100, 300 };
    fake_Player.option_sprite = 74;
    fake_Background.pages.front = 1;
    Palette_Init();
    Palette_SetToneQuiet(70);
    Score_Init();
    fake_Score.value = 99900;
    fake_Score.delta = 200;
    fake_Score.transferred = 17;
    fake_Score.lives = 4;
}

static void M_Free(FIXTURE *const fixture)
{
    Patterns_Reset(&fixture->patterns);
    Arena_Free(&fixture->arena);
}

static uint16_t M_Finish(DIALOGUE_SLIDE *const slide)
{
    uint16_t frames = 0;
    while (Dialogue_UpdateSlide(slide) == DIALOGUE_SLIDE_FRAME) {
        frames++;
        CHECK(frames <= 24);
    }
    const DIALOGUE_SLIDE before = *slide;
    CHECK_EQ_INT(Dialogue_UpdateSlide(slide), DIALOGUE_SLIDE_DONE);
    CHECK(memcmp(&before, slide, sizeof(before)) == 0);
    return frames;
}

TEST(entry_grants_retained_delta_before_palette_pages_and_the_first_frame)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const PLAYER player = fake_Player;
    const STAGE_SCROLL scroll = g_Background->pages;
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(g_Palette->tone, 70);
    DIALOGUE_SLIDE slide;
    Dialogue_BeginSlideEnter(&slide, &fixture.patterns);
    CHECK_EQ_INT(fake_Score.value, 100100);
    CHECK_EQ_INT(fake_Score.delta, 200);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    CHECK_EQ_INT(fake_Score.extends, 1);
    CHECK_EQ_INT(fake_Score.lives, 5);
    CHECK_EQ_INT(fake_Tram.codes[80 + 4], ' ');
    CHECK_EQ_INT(fake_Tram.codes[6 * TRAM_COLUMNS + 58], 0x2157);
    CHECK_EQ_INT(fake_Tram.codes[4 * TRAM_COLUMNS + 58], 0x2157);
    CHECK_EQ_INT(fake_Tram.codes[17 * TRAM_COLUMNS + 70], 0x0256);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Video.first_lines, 400);
    CHECK_EQ_INT(slide.top, 320);
    CHECK_EQ_INT(slide.bottom, 352);
    CHECK_EQ_INT(Dialogue_UpdateSlide(&slide), DIALOGUE_SLIDE_FRAME);
    CHECK_EQ_INT(slide.left, 384);
    CHECK_EQ_INT(g_Video.pages[1][330 * 640 + 200], 15);
    CHECK_EQ_INT(Dialogue_UpdateSlide(&slide), DIALOGUE_SLIDE_FRAME);
    CHECK_EQ_INT(g_Video.pages[1][330 * 640 + 200], 1);
    CHECK_EQ_INT(g_Video.pages[1][350 * 640 + 180], 2);
    CHECK_EQ_INT(g_Video.pages[1][300 * 640 + 100], 15);
    CHECK_EQ_INT(g_Video.pages[1][320 * 640 + 384], 4);
    CHECK(memcmp(&fake_Player, &player, sizeof(player)) == 0);
    CHECK(memcmp(&fake_Background.pages, &scroll, sizeof(scroll)) == 0);
    M_Free(&fixture);
}

TEST(entry_and_exit_keep_exact_frame_counts_and_restore_only_disabled_tiles)
{
    const uint8_t modes[] = { TILE_BLACK, TILE_IMAGES, TILE_DISABLED, 3, 255 };
    for (size_t i = 0; i < ARRAY_SIZE(modes); i++) {
        FIXTURE fixture;
        M_Init(&fixture);
        fake_Background.cache.mode = modes[i];
        fake_Background.pages.line = 79;
        const PLAYER player = fake_Player;
        const STAGE_SCROLL scroll = g_Background->pages;
        DIALOGUE_SLIDE slide;
        Dialogue_BeginSlideEnter(&slide, &fixture.patterns);
        CHECK_EQ_INT(slide.top, 399);
        CHECK_EQ_INT(slide.bottom, 31);
        CHECK_EQ_INT(M_Finish(&slide), 23);
        CHECK_EQ_INT(slide.left, 32);
        CHECK_EQ_INT(slide.restore_disabled, modes[i] == TILE_DISABLED);
        Dialogue_BeginSlideLeave(&slide, &fixture.patterns);
        CHECK_EQ_INT(M_Finish(&slide), 24);
        CHECK_EQ_INT(slide.left, -352);
        CHECK(!slide.restore_disabled);
        CHECK_EQ_INT(fake_Background.cache.mode, modes[i]);
        CHECK_EQ_INT(g_Video.drawing_page, g_Background->pages.back);
        CHECK_EQ_INT(g_Grcg->mode, 0);
        CHECK_EQ_INT(g_Grcg->tiles[0], 0);
        CHECK_EQ_INT(g_Grcg->tiles[1], 255);
        CHECK_EQ_INT(fake_Score.value, 100100);
        CHECK_EQ_INT(fake_Score.delta, 200);
        CHECK(memcmp(&fake_Player, &player, sizeof(player)) == 0);
        CHECK(memcmp(&fake_Background.pages, &scroll, sizeof(scroll)) == 0);
        M_Free(&fixture);
    }
}

TEST(leave_keeps_palette_and_score_and_selects_the_live_back_page_at_completion)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const SCORE score = *g_Score;
    const PALETTE_STATE before_palette = *g_Palette;
    fake_Background.pages.back = fake_Background.pages.front;
    fake_Background.cache.mode = TILE_DISABLED;
    DIALOGUE_SLIDE slide = {};
    Dialogue_BeginSlideLeave(&slide, &fixture.patterns);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(M_Finish(&slide), 24);
    CHECK_EQ_INT(fake_Background.cache.mode, TILE_DISABLED);
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    CHECK(memcmp(g_Score, &score, sizeof(score)) == 0);
    CHECK(memcmp(g_Palette, &before_palette, sizeof(before_palette)) == 0);
    M_Free(&fixture);
}

TEST(built_in_script_metadata_loads_counts_faces_and_digits)
{
    DIALOGUE_SCRIPTS scripts;
    CHECK(Result_Ignore(Scripts_LoadDialogueScripts(&scripts)));
    CHECK_EQ_INT(scripts.counts[0], 16);
    CHECK_EQ_INT(scripts.counts[8], 0);
    CHECK_EQ_INT(scripts.faces[0][0], 0);
    CHECK_EQ_INT(scripts.faces[0][1], 96);
    CHECK_EQ_INT(scripts.stage4_intro[0], 57);
    CHECK_EQ_INT(scripts.stage4_marisa[0], 57);
    CHECK_EQ_INT(scripts.stage4_before[0], 96);
    CHECK_EQ_INT(scripts.stage4_after[0], 144);
    CHECK_EQ_INT(scripts.stage4_no_continue[0], 96);
    for (size_t i = 0; i < 10; i++) {
        CHECK(scripts.digits[i].wide);
        CHECK_EQ_INT(scripts.digits[i].source_end, 2);
    }
}

TEST(sequence_waits_for_vsync_and_release_press_and_restores_pre_dialogue_pages)
{
    for (unsigned post = 0; post < 2; post++) {
        FIXTURE fixture;
        M_Init(&fixture);
        fake_Background.cache.mode = TILE_DISABLED;
        const PLAYER player = fake_Player;
        const STAGE_SCROLL scroll = g_Background->pages;
        const TRAM_CHARACTER character = { .code = 'X', .source_end = 1 };
        const TRAM_TEXT text = { "X", &character, 1, 1 };
        DIALOGUE_BOX boxes[2] = {};
        boxes[1].lines[0] = text;
        boxes[1].lines[1] = text;
        const DIALOGUE_ASSETS assets = { .boxes = boxes, .count = 2 };
        DIALOGUE_SCRIPTS scripts = {};
        scripts.counts[post] = 1;
        scripts.faces[post][0] = 255;
        DIALOGUE_RUNTIME runtime = { .box = 1 };
        memset(&g_VSync, 0, sizeof(g_VSync));
        g_VSync.count1 = 20;
        g_VSync.count2 = 30;
        g_VSync.edges = 40;
        DIALOGUE_SEQUENCE sequence;
        Dialogue_Begin(
            &sequence, &fixture.patterns, &assets, &scripts, &runtime, 0,
            post != 0);
        INPUT_SAMPLE input = { .shot = true };
        CHECK(!Dialogue_Update(&sequence, &input));
        CHECK_EQ_INT(g_VSync.count1, 0);
        CHECK_EQ_INT(g_VSync.count2, 30);
        CHECK_EQ_INT(g_VSync.edges, 40);
        const DIALOGUE_SEQUENCE waiting = sequence;
        CHECK(!Dialogue_Update(&sequence, &input));
        CHECK(memcmp(&waiting, &sequence, sizeof(sequence)) == 0);
        CHECK_EQ_INT(fake_Score.value, 100100);
        CHECK_EQ_INT(fake_Score.delta, 200);
        unsigned enter_frames = 1;
        while (sequence.phase == DIALOGUE_SEQUENCE_ENTER && enter_frames < 24) {
            Wait_VSync();
            CHECK(!Dialogue_Update(&sequence, &input));
            if (sequence.phase == DIALOGUE_SEQUENCE_ENTER) {
                enter_frames++;
            }
            CHECK(enter_frames <= 23);
        }
        CHECK_EQ_INT(enter_frames, 23);
        CHECK_EQ_INT(sequence.box.phase, DIALOGUE_CONFIRM_FRAMES);
        CHECK_EQ_INT(runtime.box, 1);
        CHECK_EQ_INT(runtime.keys, GAME_KEY_SHOT);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 14], 'X');
        CHECK_EQ_INT(fake_Tram.codes[22 * 80 + 14], 'X');
        for (unsigned i = 0; i < 5; i++) {
            Wait_VSync();
            CHECK(!Dialogue_Update(&sequence, &input));
            CHECK_EQ_INT(runtime.box, 1);
        }
        input.shot = false;
        for (unsigned i = 0; i < 4; i++) {
            Wait_VSync();
            CHECK(!Dialogue_Update(&sequence, &input));
            CHECK_EQ_INT(runtime.box, 1);
        }
        input.shot = true;
        Wait_VSync();
        const bool ready = Dialogue_Update(&sequence, &input);
        CHECK_EQ_INT(ready, post);
        CHECK_EQ_INT(runtime.box, 2);
        unsigned leave_frames = 0;
        while (sequence.phase != DIALOGUE_SEQUENCE_DONE && leave_frames < 25) {
            Wait_VSync();
            Dialogue_Update(&sequence, &input);
            leave_frames++;
            CHECK(leave_frames <= 24);
        }
        CHECK_EQ_INT(leave_frames, post != 0 ? 0 : 24);
        CHECK_EQ_INT(g_Video.drawing_page, post != 0 ? 1 : 0);
        CHECK_EQ_INT(
            fake_Background.cache.mode, post != 0 ? TILE_BLACK : TILE_DISABLED);
        CHECK_EQ_INT(fake_Score.value, 100100);
        CHECK_EQ_INT(fake_Score.delta, 200);
        CHECK_EQ_INT(fake_Score.transferred, 17);
        CHECK_EQ_INT(fake_Score.extends, 1);
        CHECK_EQ_INT(fake_Score.lives, 5);
        CHECK(memcmp(&fake_Player, &player, sizeof(player)) == 0);
        CHECK(memcmp(&fake_Background.pages, &scroll, sizeof(scroll)) == 0);
        const DIALOGUE_SEQUENCE done = sequence;
        CHECK(Dialogue_Update(&sequence, nullptr));
        CHECK(memcmp(&done, &sequence, sizeof(done)) == 0);
        M_Free(&fixture);
    }
}

typedef struct {
    VFS_SOURCE base;
    TEST_ALLOCATOR *readers;
    uint8_t text[65 * 80];
    uint8_t portraits[54 + 191 * 128];
    size_t text_size;
    size_t portrait_size;
    uint8_t stage;
    int32_t fail;
} SOURCE;

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    const SOURCE *const source = (const SOURCE *)base;
    char name[] = "stage0.txt";
    name[5] += source->stage;
    return strcmp(path, name) == 0 || strcmp(path, "miko_k.mpn") == 0;
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    SOURCE *const source = (SOURCE *)base;
    const bool portrait = strcmp(path, "miko_k.mpn") == 0;
    FAIL_IF(source->fail == (portrait ? 1 : 0), "Synthetic resource failure");
    const size_t size = portrait ? source->portrait_size : source->text_size;
    uint8_t *const bytes = Allocator_Alloc(&source->readers->allocator, size);
    memcpy(bytes, portrait ? source->portraits : source->text, size);
    Reader_OpenOwnedBuffer(
        out, bytes, size, &source->readers->allocator, nullptr);
    return OK;
}

static void M_Close(VFS_SOURCE *const source)
{
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static SOURCE *M_Source(TEST_ALLOCATOR *const readers, const uint8_t stage)
{
    SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = "synthetic dialogue";
    source->readers = readers;
    source->stage = stage;
    source->fail = -1;
    source->text_size = 160;
    source->portrait_size = sizeof(source->portraits);
    memset(source->text, ' ', sizeof(source->text));
    for (size_t offset = 0; offset < source->text_size; offset += 40) {
        source->text[offset] = (uint8_t)('A' + offset / 40);
        source->text[offset + 5] = 0;
        memset(source->text + offset + 36, 0xfd, 4);
    }
    source->text[0] = 0x82;
    source->text[1] = 0xa0;
    memcpy(source->portraits, "MPTN", 4);
    source->portraits[4] = 190;
    memset(source->portraits + 6, 0x30, 48);
    for (size_t tile = 0; tile < 191; tile++) {
        const size_t color = (tile / 16 + tile % 16) & 15;
        for (size_t plane = 0; plane < 4; plane++) {
            memset(
                source->portraits + 54 + tile * 128 + plane * 32,
                (color & (1u << plane)) != 0 ? 0xff : 0, 32);
        }
    }
    return source;
}

static void M_Empty(const DIALOGUE_ASSETS *const assets)
{
    const uint8_t *const bytes = (const uint8_t *)assets;
    for (size_t i = 0; i < sizeof(*assets); i++) {
        CHECK_EQ_INT(bytes[i], 0);
    }
}

TEST(cache_owns_all_stage_text_and_portraits_after_namespace_close)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR data;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&data);
    for (uint8_t stage = 0; stage < 6; stage++) {
        SOURCE *const source = M_Source(&readers, stage);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        Vfs_MountSource(files, "", &source->base, 0);
        DIALOGUE_ASSETS assets;
        CHECK(Result_Log(
            Scripts_LoadDialogue(files, stage, &data.allocator, &assets),
            LOG_LEVEL_ERROR));
        CHECK_EQ_INT(readers.live_blocks, 0);
        Vfs_Destroy(files);
        CHECK_EQ_INT(assets.count, 2);
        CHECK_EQ_INT(assets.faces.count, 191);
        CHECK_EQ_INT(assets.faces.pixels[190 * 256], 9);
        CHECK_EQ_INT(assets.faces.palette[15].red, 48);
        CHECK_EQ_INT(assets.blank.count, 18);
        CHECK_EQ_INT(assets.blank.source_size, 36);
        CHECK_EQ_INT(assets.boxes[0].lines[0].source_size, 5);
        CHECK_EQ_INT(assets.boxes[0].lines[1].characters[0].code, 'B');

        memset(&fake_Tram, 0xa5, sizeof(fake_Tram));
        DIALOGUE_RENDER render = { .assets = &assets };
        const DIALOGUE_VIEW view = Dialogue_View(&render);
        data.allocations_left = 0;
        view.wipe(view.context);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 14], 0x2101);
        CHECK_EQ_INT(fake_Tram.codes[22 * 80 + 49], 0x2181);
        view.text(view.context, 0, 0, 1);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 14], 0x6102);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 15], 0x6182);
        view.text(view.context, 0, 0, 2);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 14], 0x2204);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 16], 0x2101);
        CHECK_EQ_INT(fake_Tram.attributes[21 * 80 + 14], 0xe1);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 13], 0xa5a5);
        CHECK_EQ_INT(fake_Tram.codes[22 * 80 + 50], 0xa5a5);
        CHECK_EQ_INT(fake_Tram.codes[4095], 0xa5a5);
        Scripts_FreeDialogue(&assets);
        Scripts_FreeDialogue(&assets);
        M_Empty(&assets);
        CHECK_EQ_INT(data.live_blocks, 0);
        CHECK_EQ_INT(data.live_bytes, 0);
        data.allocations_left = -1;
    }
    CHECK_EQ_INT(readers.size_errors + data.size_errors, 0);
}

TEST(failed_open_length_encoding_and_portrait_load_release_every_allocation)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR data;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&data);
    for (int32_t failure = 0; failure < 9; failure++) {
        SOURCE *const source = M_Source(&readers, 2);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        Vfs_MountSource(files, "", &source->base, 0);
        if (failure < 2) {
            source->fail = failure;
        } else if (failure == 2) {
            source->text_size = 79;
        } else if (failure == 3) {
            source->text_size = sizeof(source->text);
        } else if (failure == 4) {
            source->text[120] = 0xfd;
        } else if (failure == 5) {
            memset(source->text + 80, 'A', 36);
            source->text[115] = 0x82;
        } else if (failure == 6) {
            source->portrait_size = 10;
        } else if (failure == 7) {
            source->portraits[4] = 189;
        }
        DIALOGUE_ASSETS assets;
        CHECK(!Result_Ignore(Scripts_LoadDialogue(
            files, failure == 8 ? 6 : 2, &data.allocator, &assets)));
        M_Empty(&assets);
        CHECK_EQ_INT(readers.live_blocks, 0);
        CHECK_EQ_INT(data.live_blocks, 0);
        CHECK_EQ_INT(data.live_bytes, 0);
        Vfs_Destroy(files);
    }
    CHECK_EQ_INT(readers.size_errors + data.size_errors, 0);
}

TEST(portraits_ignore_clip_and_keep_tile_row_gaps_hidden_rows_and_plane_aliases)
{
    DIALOGUE_ASSETS assets = {};
    assets.faces.count = 191;
    assets.faces.pixels = Mem_Alloc(191 * 256);
    for (size_t tile = 0; tile < 191; tile++) {
        memset(
            assets.faces.pixels + tile * 256, (int)(tile / 16 + tile % 16) & 15,
            256);
    }
    Video_Init(&g_HeapAllocator);
    memset(g_Video.pages[0], 15, VIDEO_PAGE_SIZE);
    memset(g_Video.pages[1], 6, VIDEO_PAGE_SIZE);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();
    Draw_ChargerInit();
    Draw_ChargerLoadTile(0, 1);
    Draw_ChargerLoadTile(1, 2);
    Draw_ChargerLoadTile(2, 3);
    Draw_ChargerLoadTile(3, 4);

    memset(&fake_Background.pages, 0, sizeof(fake_Background.pages));
    DIALOGUE_RENDER render = {
        .assets = &assets,
    };
    const DIALOGUE_VIEW view = Dialogue_View(&render);
    view.face(view.context, 0);
    CHECK_EQ_INT(g_Video.pages[0][328 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video.pages[0][328 * 640 + 56], 1);
    CHECK_EQ_INT(g_Video.pages[0][344 * 640 + 40], 1);
    CHECK_EQ_INT(g_Video.pages[0][360 * 640 + 40], 2);
    memset(g_Video.pages[0], 15, VIDEO_PAGE_SIZE);
    fake_Background.pages.line = 71;
    view.face(view.context, 0);
    CHECK_EQ_INT(g_Video.pages[0][399 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video.pages[0][400 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video.pages[0][40], 15);
    CHECK_EQ_INT(g_Video.pages[0][15 * 640 + 40], 1);
    CHECK_EQ_INT(g_Video.pages[0][31 * 640 + 40], 2);
    CHECK_EQ_INT(g_Video.pages[0][296], 9);
    CHECK_EQ_INT(g_Video.pages[0][312], 11);
    CHECK_EQ_INT(g_Video.pages[0][328], 13);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    CHECK_EQ_INT(g_Grcg->tiles[0], 1);
    CHECK_EQ_INT(g_Grcg->tiles[3], 4);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(g_Video.visible_page, 1);
    CHECK_EQ_INT(g_Video.first_lines, 123);
    CHECK_EQ_INT(g_Video.first_address, 456);
    CHECK_EQ_INT(g_Video.second_address, 789);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video.pages[1][i], 6);
    }
    Mem_Free(g_Video.pages[0]);
    Mem_Free(assets.faces.pixels);
}

TEST(black_portrait_clips_without_rolling_and_does_not_touch_hidden_rows)
{
    Video_Init(&g_HeapAllocator);
    memset(g_Video.pages[0], 15, VIDEO_PAGE_SIZE);

    Draw_ClipReset();
    Draw_ChargerInit();
    Draw_ChargerLoadTile(0, 1);
    Draw_ChargerLoadTile(1, 2);
    Draw_ChargerLoadTile(2, 3);
    Draw_ChargerLoadTile(3, 4);

    memset(&fake_Background.pages, 0, sizeof(fake_Background.pages));

    fake_Background.pages.line = 71;
    DIALOGUE_RENDER render = {};
    const DIALOGUE_VIEW view = Dialogue_View(&render);
    view.face(view.context, 255);
    CHECK_EQ_INT(g_Video.pages[0][399 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video.pages[0][399 * 640 + 87], 0);
    CHECK_EQ_INT(g_Video.pages[0][399 * 640 + 88], 15);
    CHECK_EQ_INT(g_Video.pages[0][400 * 640 + 40], 15);
    CHECK_EQ_INT(g_Video.pages[0][40], 15);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    for (size_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(g_Grcg->tiles[i], 0);
    }
    Mem_Free(g_Video.pages[0]);
}

TEST(continue_digits_preserve_source_reveal_boundaries_and_immutable_text)
{
    TRAM_CHARACTER characters[8];
    TRAM_CHARACTER digits[10];
    for (size_t i = 0; i < ARRAY_SIZE(characters); i++) {
        characters[i] = (TRAM_CHARACTER) {
            .code = (uint16_t)(0x2101 + i),
            .partial_code = (uint16_t)(0x6101 + i),
            .single_code = (uint16_t)(0x3101 + i),
            .source_end = (uint16_t)(i * 2 + 2),
            .wide = true,
        };
    }
    for (size_t i = 0; i < ARRAY_SIZE(digits); i++) {
        digits[i] = (TRAM_CHARACTER) {
            .code = (uint16_t)(0x2301 + i),
            .partial_code = (uint16_t)(0x6301 + i),
            .source_end = 2,
            .wide = true,
        };
    }
    const TRAM_TEXT text = { "synthetic", characters, 8, 16 };
    DIALOGUE_BOX boxes[2] = { { { text, text } }, { { text, text } } };
    const DIALOGUE_ASSETS assets = { .boxes = boxes, .count = 2 };
    const unsigned counts[] = { 1, 9, 10, 99 };
    for (size_t c = 0; c < ARRAY_SIZE(counts); c++) {
        DIALOGUE_RENDER render = { .assets = &assets };
        Dialogue_Continues(&render, 0, digits, (uint16_t)counts[c]);
        const DIALOGUE_VIEW view = Dialogue_View(&render);
        for (uint16_t bytes = 0; bytes <= 16; bytes++) {
            memset(&fake_Tram, 0xa5, sizeof(fake_Tram));
            view.text(view.context, 0, 0, bytes);
            if (bytes > 8) {
                const TRAM_CHARACTER *const tens =
                    counts[c] >= 10 ? &digits[counts[c] / 10] : &characters[4];
                const uint16_t code =
                    bytes == 9 ? tens->partial_code : tens->code;
                CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 22], code);
                CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 23], code | 0x80);
            } else {
                CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 22], 0xa5a5);
            }
            if (bytes > 10) {
                const TRAM_CHARACTER *const ones = &digits[counts[c] % 10];
                const uint16_t code =
                    bytes == 11 ? ones->partial_code : ones->code;
                CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 24], code);
                CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 25], code | 0x80);
            } else {
                CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 24], 0xa5a5);
            }
            CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 13], 0xa5a5);
        }
        CHECK(boxes[0].lines[0].characters == characters);
        CHECK_EQ_INT(characters[4].code, 0x2105);
        CHECK_EQ_INT(characters[5].code, 0x2106);
        view.text(view.context, 0, 1, 16);
        CHECK_EQ_INT(fake_Tram.codes[22 * 80 + 22], characters[4].code);
        view.text(view.context, 1, 0, 16);
        CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 24], characters[5].code);
    }
}

typedef struct {
    uint16_t bytes[128];
    uint8_t lines[128];
    uint8_t boxes[128];
    int16_t faces[128];
    uint16_t face_count;
    uint16_t text_count;
    uint16_t wipes;
    char order[256];
    uint16_t order_count;
} REQUESTS;

static void M_Wipe(void *const context)
{
    REQUESTS *const requests = context;
    requests->wipes++;
    requests->order[requests->order_count++] = 'w';
}

static void M_Face(void *const context, const int16_t face)
{
    REQUESTS *const requests = context;
    requests->faces[requests->face_count++] = face;
    requests->order[requests->order_count++] = 'f';
}

static void M_Text(
    void *const context, const uint8_t box, const uint8_t line,
    const uint16_t bytes)
{
    REQUESTS *const requests = context;
    requests->boxes[requests->text_count] = box;
    requests->lines[requests->text_count] = line;
    requests->bytes[requests->text_count++] = bytes;
    requests->order[requests->order_count++] = 't';
}

static void M_Reveal(
    DIALOGUE *const dialogue, const INPUT_SAMPLE *const sample,
    uint16_t *const frames)
{
    DIALOGUE_RESULT result = Dialogue_UpdateBox(dialogue, nullptr);
    while (dialogue->phase != DIALOGUE_CONFIRM_INPUT) {
        if (result == DIALOGUE_FRAME) {
            (*frames)++;
        }
        result = Dialogue_UpdateBox(dialogue, sample);
    }
    CHECK_EQ_INT(result, DIALOGUE_INPUT);
}

static void M_Trace(const REQUESTS *const requests, const uint16_t repeats)
{
    CHECK_EQ_INT(requests->wipes, 1);
    CHECK_EQ_INT(requests->face_count, 38 * repeats);
    CHECK_EQ_INT(requests->text_count, 34 * repeats);
    CHECK_EQ_INT(requests->order_count, 1 + 72 * repeats);
    CHECK_EQ_INT(requests->order[0], 'w');
    size_t text = 0;
    size_t order = 1;
    for (uint16_t cursor = 6; cursor <= 80; cursor += 2) {
        for (uint16_t repeat = 0; repeat < repeats; repeat++) {
            CHECK_EQ_INT(requests->order[order++], 'f');
            if (cursor <= 72) {
                CHECK_EQ_INT(requests->order[order++], 't');
                CHECK_EQ_INT(requests->boxes[text], 9);
                CHECK_EQ_INT(requests->lines[text], cursor <= 36 ? 0 : 1);
                CHECK_EQ_INT(
                    requests->bytes[text++],
                    cursor <= 36 ? cursor : cursor - 36);
            }
        }
    }
}

TEST(unheld_reveal_waits_three_frames_per_pair_and_keeps_four_face_only_steps)
{
    DIALOGUE_RUNTIME runtime = { .keys = 0xabcd, .box = 9 };
    REQUESTS requests = {};
    const DIALOGUE_VIEW view = { M_Wipe, M_Face, M_Text, &requests };
    DIALOGUE dialogue;
    Dialogue_BeginBox(&dialogue, &runtime, &view, 255);
    CHECK_EQ_INT(runtime.keys, 0xabcd);
    CHECK_EQ_INT(runtime.box, 9);
    CHECK_EQ_INT(dialogue.cursor, 6);
    CHECK_EQ_INT(dialogue.iterations, 0);
    CHECK_EQ_INT(requests.wipes, 1);
    const INPUT_SAMPLE input = {};
    uint16_t frames = 0;
    M_Reveal(&dialogue, &input, &frames);
    M_Trace(&requests, 3);
    CHECK_EQ_INT(frames, 114);
    CHECK_EQ_INT(dialogue.iterations, 114);
    CHECK_EQ_INT(dialogue.cursor, 82);
    CHECK_EQ_INT(runtime.keys, 0);
    CHECK_EQ_INT(runtime.box, 9);
    for (size_t i = 0; i < requests.face_count; i++) {
        CHECK_EQ_INT(requests.faces[i], 255);
    }
}

TEST(space_accelerates_but_confirmation_ignores_space_and_movement)
{
    DIALOGUE_RUNTIME runtime = { .box = 9 };
    REQUESTS requests = {};
    const DIALOGUE_VIEW view = { M_Wipe, M_Face, M_Text, &requests };
    DIALOGUE dialogue;
    Dialogue_BeginBox(&dialogue, &runtime, &view, 57);
    const INPUT_SAMPLE input = { .space = true };
    uint16_t frames = 0;
    M_Reveal(&dialogue, &input, &frames);
    M_Trace(&requests, 1);
    CHECK_EQ_INT(frames, 0);
    CHECK_EQ_INT(runtime.keys, GAME_KEY_SHOT);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &input), DIALOGUE_FRAME);
    CHECK_EQ_INT(dialogue.wait.key_phase, WAIT_KEY_RELEASE);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &input), DIALOGUE_FRAME);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &input), DIALOGUE_FRAME);
    CHECK_EQ_INT(dialogue.wait.key_phase, WAIT_KEY_PRESS);
    const INPUT_SAMPLE movement = { .up = true, .q = true };
    for (size_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &movement), DIALOGUE_FRAME);
    }
    CHECK_EQ_INT(runtime.box, 9);
    const INPUT_SAMPLE shot = { .shot = true };
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &shot), DIALOGUE_FRAME);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &shot), DIALOGUE_DONE);
    CHECK_EQ_INT(runtime.box, 10);
    CHECK_EQ_INT(runtime.keys, GAME_KEY_SHOT);
    const DIALOGUE completed = dialogue;
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, nullptr), DIALOGUE_DONE);
    CHECK(memcmp(&completed, &dialogue, sizeof(dialogue)) == 0);
    M_Trace(&requests, 1);
}

TEST(speed_changes_keep_loop_count_and_frame_resume_does_not_sample_keys)
{
    DIALOGUE_RUNTIME runtime = {};
    DIALOGUE dialogue;
    Dialogue_BeginBox(&dialogue, &runtime, nullptr, 0);
    const INPUT_SAMPLE idle = {};
    const INPUT_SAMPLE held = { .right = true };
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &held), DIALOGUE_INPUT);
    CHECK_EQ_INT(runtime.keys, 0);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &idle), DIALOGUE_FRAME);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &held), DIALOGUE_INPUT);
    CHECK_EQ_INT(runtime.keys, 0);
    CHECK_EQ_INT(dialogue.cursor, 6);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &held), DIALOGUE_INPUT);
    CHECK_EQ_INT(dialogue.cursor, 8);
    CHECK_EQ_INT(dialogue.iterations, 2);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &idle), DIALOGUE_FRAME);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, nullptr), DIALOGUE_INPUT);
    CHECK_EQ_INT(dialogue.cursor, 10);
    CHECK_EQ_INT(dialogue.iterations, 3);
}

TEST(confirmation_releases_held_key_and_keeps_byte_wrap_and_last_reveal_mask)
{
    DIALOGUE_RUNTIME runtime = { .box = 255 };
    DIALOGUE dialogue;
    Dialogue_BeginBox(&dialogue, &runtime, nullptr, 0);
    const INPUT_SAMPLE held = { .cancel = true };
    uint16_t frames = 0;
    M_Reveal(&dialogue, &held, &frames);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &held), DIALOGUE_FRAME);
    const INPUT_SAMPLE idle = {};
    for (size_t i = 0; i < 2; i++) {
        CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &idle), DIALOGUE_FRAME);
    }
    CHECK_EQ_INT(dialogue.wait.key_phase, WAIT_KEY_RELEASE);
    for (size_t i = 0; i < 2; i++) {
        CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &idle), DIALOGUE_FRAME);
    }
    CHECK_EQ_INT(dialogue.wait.key_phase, WAIT_KEY_PRESS);
    const INPUT_SAMPLE extra = { .extra_group_3 = true };
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &extra), DIALOGUE_FRAME);
    CHECK_EQ_INT(Dialogue_UpdateBox(&dialogue, &extra), DIALOGUE_DONE);
    CHECK_EQ_INT(runtime.box, 0);
    CHECK_EQ_INT(runtime.keys, GAME_KEY_CANCEL);
}
