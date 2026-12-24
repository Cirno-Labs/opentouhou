#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/fakes/background.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/playfield.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/background.h"
#include "th02/dialogue.h"
#include "th02/display/draw.h"
#include "th02/player.h"
#include "th02/stage.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/base/string.h"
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
    Stage_Init();
    TestTram_Init();
    memset(fixture, 0, sizeof(*fixture));
    memset(&fake_Player, 0, sizeof(fake_Player));
    Arena_Create(&fixture->arena, "dialogue slide test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    TestVideo_Fill(0, 15);
    TestVideo_Fill(1, 15);
    Draw_ClipReset();
    TestTram_Fill(0xa5, 0xa5);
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
    fake_Playfield.front = 1;
    Palette_Bind(Video_SetDac);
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

static const DIALOGUE_ASSETS m_NoBoxes = {};

static void M_Enter(
    FIXTURE *const fixture, DIALOGUE_SEQUENCE *const sequence,
    DIALOGUE_RUNTIME *const runtime)
{
    Dialogue_BeginPart(
        sequence, &fixture->patterns, &m_NoBoxes, runtime, nullptr, 0);
}

// Runs a slide to its end, counting the frames it waits.
static uint16_t M_Finish(DIALOGUE_SEQUENCE *const sequence)
{
    const INPUT_SAMPLE input = {};
    uint16_t frames = 0;
    while (!Dialogue_Update(sequence, &input)) {
        frames++;
        CHECK(frames <= 24);
        Wait_VSync();
    }
    CHECK(Dialogue_Update(sequence, &input));
    return frames;
}

TEST(entry_grants_retained_delta_before_palette_pages_and_the_first_frame)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const PLAYER player = fake_Player;
    const STAGE_SCROLL scroll = g_Background->page_scroll;
    const PLAYFIELD_PAGES pages = *g_PlayfieldPages;
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Palette->tone, 70);
    DIALOGUE_SEQUENCE sequence;
    DIALOGUE_RUNTIME runtime = {};
    M_Enter(&fixture, &sequence, &runtime);
    CHECK_EQ_INT(fake_Score.value, 100100);
    CHECK_EQ_INT(fake_Score.delta, 200);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    CHECK_EQ_INT(fake_Score.extends, 1);
    CHECK_EQ_INT(fake_Score.lives, 5);
    CHECK_EQ_INT(TestTram_Code(80 + 4), 0);
    CHECK_EQ_INT(TestTram_Code(6 * TEXT_COLUMNS + 58), 0x2157);
    CHECK_EQ_INT(TestTram_Code(4 * TEXT_COLUMNS + 58), 0x2157);
    CHECK_EQ_INT(TestTram_Code(17 * TEXT_COLUMNS + 70), 0x0256);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 400);
    const INPUT_SAMPLE input = {};
    CHECK(!Dialogue_Update(&sequence, &input));
    CHECK_EQ_INT(g_Video->pages[1][330 * 640 + 200], 15);
    Wait_VSync();
    CHECK(!Dialogue_Update(&sequence, &input));
    CHECK_EQ_INT(g_Video->pages[1][330 * 640 + 200], 1);
    CHECK_EQ_INT(g_Video->pages[1][350 * 640 + 180], 2);
    CHECK_EQ_INT(g_Video->pages[1][300 * 640 + 100], 15);
    CHECK_EQ_INT(g_Video->pages[1][320 * 640 + 384], 4);
    CHECK(memcmp(&fake_Player, &player, sizeof(player)) == 0);
    CHECK(memcmp(&fake_Background.page_scroll, &scroll, sizeof(scroll)) == 0);
    CHECK(memcmp(&fake_Playfield, &pages, sizeof(pages)) == 0);
    M_Free(&fixture);
}

TEST(entry_and_exit_keep_exact_frame_counts)
{
    const uint8_t modes[] = { TILE_BLACK, TILE_IMAGES, TILE_DISABLED, 3, 255 };
    for (size_t i = 0; i < ARRAY_SIZE(modes); i++) {
        FIXTURE fixture;
        M_Init(&fixture);
        fake_Background.cache.mode = modes[i];
        fake_Playfield.scroll = 79;
        const PLAYER player = fake_Player;
        const STAGE_SCROLL scroll = g_Background->page_scroll;
        const PLAYFIELD_PAGES pages = *g_PlayfieldPages;
        DIALOGUE_SEQUENCE sequence;
        DIALOGUE_RUNTIME runtime = {};
        M_Enter(&fixture, &sequence, &runtime);
        CHECK_EQ_INT(M_Finish(&sequence), 23);
        Dialogue_SlideOut(&sequence);
        CHECK_EQ_INT(M_Finish(&sequence), 24);
        CHECK_EQ_INT(fake_Background.cache.mode, modes[i]);
        CHECK_EQ_INT(g_Video->drawing_page, g_PlayfieldPages->back);
        CHECK_EQ_INT(fake_Score.value, 100100);
        CHECK_EQ_INT(fake_Score.delta, 200);
        CHECK(memcmp(&fake_Player, &player, sizeof(player)) == 0);
        CHECK(
            memcmp(&fake_Background.page_scroll, &scroll, sizeof(scroll)) == 0);
        CHECK(memcmp(&fake_Playfield, &pages, sizeof(pages)) == 0);
        M_Free(&fixture);
    }
}

TEST(leave_keeps_palette_and_score_and_selects_the_live_back_page_at_completion)
{
    FIXTURE fixture;
    M_Init(&fixture);
    DIALOGUE_SEQUENCE sequence;
    DIALOGUE_RUNTIME runtime = {};
    M_Enter(&fixture, &sequence, &runtime);
    M_Finish(&sequence);
    const SCORE score = *g_Score;
    const PALETTE_STATE before_palette = *g_Palette;
    fake_Playfield.back = fake_Playfield.front;
    fake_Background.cache.mode = TILE_DISABLED;
    Dialogue_SlideOut(&sequence);
    CHECK_EQ_INT(M_Finish(&sequence), 24);
    CHECK_EQ_INT(fake_Background.cache.mode, TILE_DISABLED);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK(memcmp(g_Score, &score, sizeof(score)) == 0);
    CHECK(memcmp(g_Palette, &before_palette, sizeof(before_palette)) == 0);
    M_Free(&fixture);
}

static FONTS_TRAM_GLYPH M_Glyph(
    const uint16_t code, const bool wide, const uint16_t source_end)
{
    const TEXT_GLYPH cells = TestTram_Glyph(code, wide);
    return (FONTS_TRAM_GLYPH) { cells, cells, source_end };
}

static RESULT M_LoadDialogue(
    VFS *const files, const uint8_t stage, const ALLOCATOR *const allocator,
    DIALOGUE_ASSETS *const out)
{
    TEXT_FONT font = TestTram_OpenFont();
    const RESULT result =
        Scripts_LoadDialogue(files, stage, &font, allocator, out);
    FontRom_Free(font.rom);
    return result;
}

TEST(built_in_script_metadata_loads_counts_faces_and_digits)
{
    DIALOGUE_SCRIPTS scripts;
    TEXT_FONT font = TestTram_OpenFont();
    CHECK(Result_Ignore(Scripts_LoadDialogueScripts(&font, &scripts)));
    FontRom_Free(font.rom);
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
        CHECK_EQ_INT(scripts.digits[i].full.advance, 16);
        CHECK_EQ_INT(scripts.digits[i].full.rows[0], 0x0383);
        CHECK_EQ_INT(scripts.digits[i].full.rows[1], (0x30 + i) * 0x101);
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
        const STAGE_SCROLL scroll = g_Background->page_scroll;
        const PLAYFIELD_PAGES pages = *g_PlayfieldPages;
        const FONTS_TRAM_GLYPH glyph = M_Glyph('X', false, 1);
        const FONTS_TRAM_TEXT text = { &glyph, 1 };
        DIALOGUE_BOX boxes[2] = {};
        boxes[1].lines[0] = text;
        boxes[1].lines[1] = text;
        const DIALOGUE_ASSETS assets = { .boxes = boxes, .count = 2 };
        DIALOGUE_SCRIPTS scripts = {};
        scripts.counts[post] = 1;
        scripts.faces[post][0] = 255;
        DIALOGUE_RUNTIME runtime = { .box = 1 };
        TestVSync_Set(20, 30, 10);
        DIALOGUE_SEQUENCE sequence;
        Dialogue_Begin(
            &sequence, &fixture.patterns, &assets, &scripts, &runtime, 0,
            post != 0);
        INPUT_SAMPLE input = { .shot = true };
        CHECK(!Dialogue_Update(&sequence, &input));
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(g_WaitVSync->count2, 30);
        CHECK_EQ_INT(g_WaitVSync->edges, 40);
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
        CHECK_EQ_INT(TestTram_Code(21 * 80 + 14), 'X');
        CHECK_EQ_INT(TestTram_Code(22 * 80 + 14), 'X');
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
        CHECK_EQ_INT(g_Video->drawing_page, post != 0 ? 1 : 0);
        CHECK_EQ_INT(
            fake_Background.cache.mode, post != 0 ? TILE_BLACK : TILE_DISABLED);
        CHECK_EQ_INT(fake_Score.value, 100100);
        CHECK_EQ_INT(fake_Score.delta, 200);
        CHECK_EQ_INT(fake_Score.transferred, 17);
        CHECK_EQ_INT(fake_Score.extends, 1);
        CHECK_EQ_INT(fake_Score.lives, 5);
        CHECK(memcmp(&fake_Player, &player, sizeof(player)) == 0);
        CHECK(
            memcmp(&fake_Background.page_scroll, &scroll, sizeof(scroll)) == 0);
        CHECK(memcmp(&fake_Playfield, &pages, sizeof(pages)) == 0);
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
    const char *overlay;
} SOURCE;

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    const SOURCE *const source = (const SOURCE *)base;
    char name[] = "stage0.txt";
    name[5] += source->stage;
    if (source->overlay != nullptr && Str_EndsWith(path, ".lines")) {
        return strncmp(path, name, sizeof(name) - 1) == 0
            && strlen(path) == sizeof(name) - 1 + strlen(".lines");
    }
    return strcmp(path, name) == 0 || strcmp(path, "miko_k.mpn") == 0;
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    SOURCE *const source = (SOURCE *)base;
    if (Str_EndsWith(path, ".lines")) {
        Reader_OpenBuffer(
            out, source->overlay, strlen(source->overlay), nullptr);
        return OK;
    }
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
    TestAllocator_Init(&readers);
    for (uint8_t stage = 0; stage < 6; stage++) {
        ARENA arena;
        Arena_Create(&arena, "dialogue", 16 * 1024 * 1024);
        SOURCE *const source = M_Source(&readers, stage);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        Vfs_MountSource(files, "", &source->base, 0);
        DIALOGUE_ASSETS assets;
        CHECK(Result_Log(
            M_LoadDialogue(files, stage, Arena_Allocator(&arena), &assets),
            LOG_LEVEL_ERROR));
        CHECK_EQ_INT(readers.live_blocks, 0);
        Vfs_Destroy(files);
        CHECK_EQ_INT(assets.count, 2);
        CHECK_EQ_INT(assets.faces.count, 191);
        CHECK_EQ_INT(assets.faces.pixels[190 * 256], 9);
        CHECK_EQ_INT(assets.faces.palette[15].red, 48);
        CHECK_EQ_INT(assets.blank.count, 18);
        CHECK_EQ_INT(assets.blank.glyphs[17].source_end, 36);
        const FONTS_TRAM_TEXT *const line = &assets.boxes[0].lines[0];
        CHECK_EQ_INT(line->glyphs[line->count - 1].source_end, 5);
        CHECK_EQ_INT(assets.boxes[0].lines[1].glyphs[0].full.rows[0], 'B' << 8);
        Arena_Free(&arena);
    }
    CHECK_EQ_INT(readers.size_errors, 0);
}

TEST(overlay_replaces_a_box_line_with_blanks_for_missing_glyphs)
{
    TEST_ALLOCATOR readers;
    TestAllocator_Init(&readers);
    ARENA arena;
    Arena_Create(&arena, "dialogue", 16 * 1024 * 1024);
    SOURCE *const source = M_Source(&readers, 3);
    source->overlay = "1.0\tXY\xF0\x9F\x98\x80\n";
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &source->base, 0);
    DIALOGUE_ASSETS assets;
    CHECK(Result_Log(
        M_LoadDialogue(files, 3, Arena_Allocator(&arena), &assets),
        LOG_LEVEL_ERROR));
    Vfs_Destroy(files);
    const FONTS_TRAM_TEXT *const line = &assets.boxes[1].lines[0];
    CHECK_EQ_INT(line->count, 3);
    CHECK_EQ_INT(line->glyphs[0].full.rows[0], 'X' << 8);
    CHECK_EQ_INT(line->glyphs[1].source_end, 2);
    CHECK_EQ_INT(line->glyphs[2].full.advance, 16);
    CHECK_EQ_INT(line->glyphs[2].full.rows[0], 0);
    CHECK_EQ_INT(line->glyphs[2].source_end, 4);
    CHECK_EQ_INT(assets.boxes[1].lines[1].glyphs[0].full.rows[0], 'D' << 8);
    Arena_Free(&arena);
    CHECK_EQ_INT(readers.live_blocks, 0);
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
        CHECK(!Result_Ignore(M_LoadDialogue(
            files, failure == 8 ? 6 : 2, &data.allocator, &assets)));
        M_Empty(&assets);
        CHECK_EQ_INT(readers.live_blocks, 0);
        CHECK_EQ_INT(data.live_blocks, 0);
        CHECK_EQ_INT(data.live_bytes, 0);
        Vfs_Destroy(files);
    }
    CHECK_EQ_INT(readers.size_errors + data.size_errors, 0);
}

// Shows one box of a bare part, drawing its face and first text bytes.
static void M_ShowFace(const DIALOGUE_ASSETS *const assets, const uint8_t face)
{
    const uint8_t faces[] = { face };
    DIALOGUE_RUNTIME runtime = {};
    DIALOGUE_SEQUENCE sequence;
    Dialogue_BeginBare(&sequence, nullptr, assets, &runtime, faces, 1);
    const INPUT_SAMPLE input = {};
    CHECK(!Dialogue_Update(&sequence, &input));
}

TEST(portraits_ignore_clip_and_keep_tile_row_gaps_hidden_rows_and_plane_aliases)
{
    DIALOGUE_BOX box = {};
    DIALOGUE_ASSETS assets = { .boxes = &box, .count = 1 };
    assets.faces.count = 191;
    assets.faces.pixels = Mem_Alloc(191 * 256);
    for (size_t tile = 0; tile < 191; tile++) {
        memset(
            assets.faces.pixels + tile * 256, (int)(tile / 16 + tile % 16) & 15,
            256);
    }
    TestVideo_Init();
    TestVideo_Fill(0, 15);
    TestVideo_Fill(1, 6);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();

    memset(
        &fake_Background.page_scroll, 0, sizeof(fake_Background.page_scroll));
    memset(&fake_Playfield, 0, sizeof(fake_Playfield));
    M_ShowFace(&assets, 0);
    CHECK_EQ_INT(g_Video->pages[0][328 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video->pages[0][328 * 640 + 56], 1);
    CHECK_EQ_INT(g_Video->pages[0][344 * 640 + 40], 1);
    CHECK_EQ_INT(g_Video->pages[0][360 * 640 + 40], 2);
    TestVideo_Fill(0, 15);
    fake_Playfield.scroll = 71;
    M_ShowFace(&assets, 0);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video->pages[0][400 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video->pages[0][40], 15);
    CHECK_EQ_INT(g_Video->pages[0][15 * 640 + 40], 1);
    CHECK_EQ_INT(g_Video->pages[0][31 * 640 + 40], 2);
    CHECK_EQ_INT(g_Video->pages[0][296], 9);
    CHECK_EQ_INT(g_Video->pages[0][312], 11);
    CHECK_EQ_INT(g_Video->pages[0][328], 13);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[1][i], 6);
    }
    TestVideo_Free();
    Mem_Free(assets.faces.pixels);
}

TEST(black_portrait_clips_without_rolling_and_does_not_touch_hidden_rows)
{
    TestVideo_Init();
    TestVideo_Fill(0, 15);

    Draw_ClipReset();

    memset(
        &fake_Background.page_scroll, 0, sizeof(fake_Background.page_scroll));
    memset(&fake_Playfield, 0, sizeof(fake_Playfield));

    fake_Playfield.scroll = 71;
    DIALOGUE_BOX box = {};
    const DIALOGUE_ASSETS assets = { .boxes = &box, .count = 1 };
    M_ShowFace(&assets, 255);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 87], 0);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 88], 15);
    CHECK_EQ_INT(g_Video->pages[0][400 * 640 + 40], 15);
    CHECK_EQ_INT(g_Video->pages[0][40], 15);
    TestVideo_Free();
}

TEST(continue_digits_replace_the_first_line_tens_and_ones)
{
    FONTS_TRAM_GLYPH glyphs[8];
    FONTS_TRAM_GLYPH digits[10];
    for (size_t i = 0; i < ARRAY_SIZE(glyphs); i++) {
        glyphs[i] =
            M_Glyph((uint16_t)(0x2101 + i), true, (uint16_t)(i * 2 + 2));
        glyphs[i].partial = TestTram_Glyph((uint16_t)(0x6101 + i), true);
    }
    for (size_t i = 0; i < ARRAY_SIZE(digits); i++) {
        digits[i] = M_Glyph((uint16_t)(0x2301 + i * 0x100), true, 2);
    }
    const FONTS_TRAM_TEXT text = { glyphs, 8 };
    DIALOGUE_BOX boxes[2] = { { { text, text } }, { { text, text } } };
    const DIALOGUE_ASSETS assets = { .boxes = boxes, .count = 2 };
    const unsigned counts[] = { 1, 9, 10, 99 };
    TestVideo_Init();
    Draw_ClipReset();
    memset(
        &fake_Background.page_scroll, 0, sizeof(fake_Background.page_scroll));
    memset(&fake_Playfield, 0, sizeof(fake_Playfield));
    for (size_t c = 0; c < ARRAY_SIZE(counts); c++) {
        TestTram_Fill(0xa5, 0xa5);
        const uint8_t faces[] = { 255 };
        DIALOGUE_RUNTIME runtime = {};
        DIALOGUE_SEQUENCE sequence;
        Dialogue_BeginBare(&sequence, nullptr, &assets, &runtime, faces, 1);
        Dialogue_WriteContinues(
            &sequence.render, 0, digits, (uint16_t)counts[c]);
        const INPUT_SAMPLE held = { .shot = true };
        CHECK(!Dialogue_Update(&sequence, &held));
        const uint16_t tens = counts[c] >= 10
            ? (uint16_t)(0x2301 + counts[c] / 10 * 0x100)
            : 0x2105;
        const uint16_t ones = (uint16_t)(0x2301 + counts[c] % 10 * 0x100);
        CHECK_EQ_INT(TestTram_Code(21 * 80 + 22), tens);
        CHECK_EQ_INT(TestTram_Code(21 * 80 + 23), tens | 0x80);
        CHECK_EQ_INT(TestTram_Code(21 * 80 + 24), ones);
        CHECK_EQ_INT(TestTram_Code(21 * 80 + 25), ones | 0x80);
        CHECK_EQ_INT(TestTram_Code(21 * 80 + 13), 0xa5);
        CHECK_EQ_INT(TestTram_Code(22 * 80 + 22), 0x2105);
        CHECK(boxes[0].lines[0].glyphs == glyphs);
        CHECK_EQ_INT(glyphs[4].full.rows[0], 0x0585);
    }
    TestVideo_Free();
}

static DIALOGUE_BOX m_Boxes[10];
static const DIALOGUE_ASSETS m_Boxes10 = { .boxes = m_Boxes, .count = 10 };

static void M_BeginBox(
    DIALOGUE_SEQUENCE *const sequence, DIALOGUE_RUNTIME *const runtime)
{
    static const uint8_t faces[] = { 255 };
    TestVideo_Init();
    TestVideo_Fill(0, 15);
    Draw_ClipReset();
    memset(
        &fake_Background.page_scroll, 0, sizeof(fake_Background.page_scroll));
    memset(&fake_Playfield, 0, sizeof(fake_Playfield));
    Dialogue_BeginBare(sequence, nullptr, &m_Boxes10, runtime, faces, 1);
}

// Runs the next frame of a box; the first call needs no VSync.
static bool M_Step(
    DIALOGUE_SEQUENCE *const sequence, const INPUT_SAMPLE *const input)
{
    Wait_VSync();
    return Dialogue_Update(sequence, input);
}

TEST(unheld_reveal_waits_three_frames_per_pair_and_keeps_four_face_only_steps)
{
    for (uint16_t idle_frames = 113; idle_frames <= 114; idle_frames++) {
        DIALOGUE_RUNTIME runtime = { .keys = 0xabcd, .box = 9 };
        DIALOGUE_SEQUENCE sequence;
        M_BeginBox(&sequence, &runtime);
        CHECK_EQ_INT(runtime.keys, 0xabcd);
        const INPUT_SAMPLE idle = {};
        for (uint16_t frame = 0; frame < idle_frames; frame++) {
            CHECK(!M_Step(&sequence, &idle));
            CHECK_EQ_INT(runtime.keys, 0);
        }
        CHECK_EQ_INT(g_Video->pages[0][328 * 640 + 40], 0);
        const INPUT_SAMPLE movement = { .right = true };
        CHECK(!M_Step(&sequence, &movement));
        CHECK_EQ_INT(runtime.keys != 0, idle_frames == 113);
        CHECK_EQ_INT(runtime.box, 9);
        TestVideo_Free();
    }
}

TEST(space_accelerates_but_confirmation_ignores_space_and_movement)
{
    DIALOGUE_RUNTIME runtime = { .box = 9 };
    DIALOGUE_SEQUENCE sequence;
    M_BeginBox(&sequence, &runtime);
    const INPUT_SAMPLE input = { .alt_shot = true };
    CHECK(!Dialogue_Update(&sequence, &input));
    CHECK_EQ_INT(runtime.keys, GAME_KEY_SHOT);
    CHECK(!M_Step(&sequence, &input));
    CHECK(!M_Step(&sequence, &input));
    const INPUT_SAMPLE movement = { .up = true, .quit = true };
    for (size_t i = 0; i < 6; i++) {
        CHECK(!M_Step(&sequence, &movement));
    }
    CHECK_EQ_INT(runtime.box, 9);
    const INPUT_SAMPLE shot = { .shot = true };
    CHECK(!M_Step(&sequence, &shot));
    CHECK(M_Step(&sequence, &shot));
    CHECK_EQ_INT(runtime.box, 10);
    CHECK_EQ_INT(runtime.keys, GAME_KEY_SHOT);
    CHECK(Dialogue_Update(&sequence, nullptr));
    TestVideo_Free();
}

TEST(confirmation_releases_held_key_before_any_mapped_press)
{
    DIALOGUE_RUNTIME runtime = {};
    DIALOGUE_SEQUENCE sequence;
    M_BeginBox(&sequence, &runtime);
    const INPUT_SAMPLE held = { .cancel = true };
    CHECK(!Dialogue_Update(&sequence, &held));
    const INPUT_SAMPLE idle = {};
    for (size_t i = 0; i < 4; i++) {
        CHECK(!M_Step(&sequence, &idle));
    }
    const INPUT_SAMPLE extra = { .advance_3 = true };
    CHECK(!M_Step(&sequence, &extra));
    CHECK(M_Step(&sequence, &extra));
    CHECK_EQ_INT(runtime.box, 1);
    CHECK_EQ_INT(runtime.keys, GAME_KEY_CANCEL);
    TestVideo_Free();
}
