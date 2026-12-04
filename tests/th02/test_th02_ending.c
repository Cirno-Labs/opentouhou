#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/saves.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_vsync.h"
#include "th02/assets/pictures.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"
#include "th02/program.h"
#include "th02/scenes/ending.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

typedef struct {
    ARENA arena;

    ENDING_ASSETS assets;
    FONTS_TEXT lines[94];
    DRAW_TEXT_GLYPH glyphs[22];
    TEXT_CHARACTER characters[22];
    uint16_t rows[16];
    FONTS_TEXT titles[12];
    DRAW_TEXT_GLYPH title_glyphs[12];
    uint16_t title_masks[12][16];
    SESSION session;
    bool extra_unlocked;
} ENDING_FIXTURE;

// Counts the songs loaded and keeps the last, which outlive the fake log
// that each update clears.
static int m_Songs;
static int64_t m_Song;

static int M_Songs(void)
{
    return m_Songs + Fake_CallCount("Audio_LoadSong");
}

static int64_t M_Song(void)
{
    return Fake_GetReturn("Audio_LoadSong:song", m_Song);
}

static void M_EndingInit(ENDING_FIXTURE *const f)
{
    Fake_Reset();
    m_Songs = 0;
    m_Song = -1;
    TestPalette_Zero();
    Draw_ChargerInit();
    Text_InitRam();
    memset(f, 0, sizeof(*f));
    Arena_Init(&f->arena, "Ending owner test", 8 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&f->arena);
    Video_Init(allocator);
    Draw_ClipReset();
    Palette_Init();
    TestVSync_Set(0, 0, 0);
    Patterns_Init(&f->assets.title, allocator);
    uint8_t title[16 * 32];
    memset(title, 7, sizeof(title));
    for (uint16_t slot = 0; slot < 60; slot++) {
        CHECK(Result_Ignore(
            Patterns_Put(&f->assets.title, slot, 16, 32, title, 0)));
    }
    f->rows[0] = 0x8000;
    for (size_t glyph = 0; glyph < 22; glyph++) {
        f->glyphs[glyph] = (DRAW_TEXT_GLYPH) { f->rows, true };
        f->characters[glyph].source_end = (uint16_t)((glyph + 1) * 2);
    }
    for (size_t line = 0; line < ARRAY_SIZE(f->lines); line++) {
        f->lines[line].glyphs = f->glyphs;
        f->lines[line].count = 22;
        f->lines[line].cells.characters = f->characters;
    }
    f->assets.story[ENDING_STORY_BAD] = (ENDING_TEXT_SCRIPT) { f->lines, 51 };
    f->assets.story[ENDING_STORY_GOOD] = (ENDING_TEXT_SCRIPT) { f->lines, 94 };
    for (size_t route = 0; route < ENDING_STORY_COUNT; route++) {
        f->assets.verdict[route] = (ENDING_TEXT_SCRIPT) { f->lines, 12 };
    }
    for (size_t label = 0; label < ENDING_LABEL_COUNT; label++) {
        f->assets.labels.text[label] = f->lines[0];
    }
    for (size_t image = 0; image < ENDING_IMAGE_COUNT; image++) {
        PI_IMAGE *const pixels = &f->assets.images.images[image];
        pixels->width = 640;
        pixels->height = 400;
        pixels->pixels = Allocator_Alloc(allocator, VIDEO_VISIBLE_SIZE);
        memset(pixels->pixels, (int)(image + 1), VIDEO_VISIBLE_SIZE);
    }
    f->session.stage = 127;
    f->session.rank = 1;
    f->session.start_lives = 2;
    f->session.start_bombs = 3;
    f->session.score = 1234567;
    f->session.skill = 77;
}

// Begins the scene over the fixture; it restarts the VSync counters.
static void M_EndingBegin(ENDING_FIXTURE *const f)
{
    g_Program.assets.ending = f->assets;
    g_Program.run.session = f->session;
    fake_Saves.clears.extra_unlocked = f->extra_unlocked;
    CHECK(Result_Log(g_SceneEnding.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK(g_Program.run.ending_program);
}

typedef struct {
    bool complete;
} M_EVENTS;

// Runs one update; the ending is complete once it requests the entry.
static M_EVENTS M_Update(
    const INPUT_SAMPLE *const input, const bool music_active,
    const uint16_t measure)
{
    static INPUT_SAMPLE sample;
    if (input != nullptr) {
        sample = *input;
    } else {
        memset(&sample, 0, sizeof(sample));
    }
    Input_Latch(&sample);
    m_Songs = M_Songs();
    m_Song = M_Song();
    Fake_Reset();
    Fake_Return(Audio_IsMusicOn, music_active);
    Fake_Return(Audio_GetSongMeasure, measure);
    g_SceneEnding.update();
    if (Fake_CallCount("Scene_Request") == 0) {
        return (M_EVENTS) {};
    }
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_SCORE_ENTRY);
    return (M_EVENTS) { .complete = true };
}

// Fills images first..last with one value per picture quarter.
static void M_QuarterImages(
    ENDING_FIXTURE *const f, const size_t first, const size_t last)
{
    for (size_t i = first; i <= last; i++) {
        uint8_t *const pixels = f->assets.images.images[i].pixels;
        for (size_t y = 0; y < 400; y++) {
            for (size_t x = 0; x < 640; x++) {
                pixels[y * 640 + x] = (uint8_t)(1 + i + x / 320 + y / 200 * 2);
            }
        }
    }
}

static bool M_VerdictShown(void)
{
    return g_Video->pages[0][0] == ENDING_IMAGE_VERDICT + 1;
}

// Runs the story and credits with music and fast-forward until the verdict
// draws its picture, returning the frames waited.
static size_t M_RunToVerdict(ENDING_FIXTURE *const f)
{
    M_EndingBegin(f);
    INPUT_SAMPLE input = { .shot = true };
    CHECK(!M_Update(&input, true, UINT16_MAX).complete);
    for (size_t frame = 0; frame < 15000; frame++) {
        Wait_VSync();
        input.shot = frame % 8 >= 4;
        CHECK(!M_Update(&input, true, UINT16_MAX).complete);
        if (M_VerdictShown()) {
            return frame + 1;
        }
    }
    CHECK(false);
    return 0;
}

TEST(entry_retains_the_displayed_palette_through_the_initial_wait)
{
    for (unsigned extra = 0; extra < 2; extra++) {
        ENDING_FIXTURE f;
        M_EndingInit(&f);
        if (extra != 0) {
            f.session.rank = SESSION_EXTRA_RANK;
            f.extra_unlocked = true;
        }
        TestPalette_FillColors(0xaa);
        Palette_SetTone(75);
        GFX_COLOR displayed[16];
        memcpy(displayed, g_Video->palette, sizeof(displayed));
        M_EndingBegin(&f);
        CHECK(memcmp(displayed, g_Video->palette, sizeof(displayed)) == 0);
        const INPUT_SAMPLE input = {};
        for (unsigned i = 0; i < 99; i++) {
            Wait_VSync();
            CHECK(!M_Update(&input, false, 0).complete);
            CHECK(memcmp(displayed, g_Video->palette, sizeof(displayed)) == 0);
        }
        Arena_Free(&f.arena);
    }
}

TEST(normal_routes_keep_one_cache_through_story_credits_and_verdict)
{
    static const size_t ENDING_FRAMES[2] = { 8451, 5939 };
    for (size_t route = 0; route < 2; route++) {
        ENDING_FIXTURE f;
        M_EndingInit(&f);
        f.session.continues_used = route == 0 ? 0 : 1;
        f.session.shot_type = route == 0 ? 0 : 2;
        const SESSION saved = f.session;
        M_EndingBegin(&f);
        INPUT_SAMPLE input = { .shot = true };
        CHECK(!M_Update(&input, false, 0).complete);
        for (size_t frame = 0; frame < 99; frame++) {
            Wait_VSync();
            CHECK(!M_Update(&input, false, 0).complete);
        }
        bool done = false;
        size_t frame;
        for (frame = 99; frame < 15000 && !done; frame++) {
            Wait_VSync();
            input.shot = frame % 8 >= 4;
            done = M_Update(&input, route != 0, UINT16_MAX).complete;
        }
        CHECK(done);
        CHECK_EQ_INT(frame, ENDING_FRAMES[route]);
        CHECK_EQ_INT(M_Songs(), 2);
        CHECK_EQ_INT(M_Song(), MUSIC_ENDING);
        CHECK_EQ_INT(g_WaitVSync->count2, frame);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(g_Video->pages[0][0], 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        CHECK(memcmp(&saved, &g_Program.run.session, sizeof(saved)) == 0);
        CHECK(M_Update(nullptr, false, 0).complete);
        Arena_Free(&f.arena);
    }
}

TEST(extra_clear_fades_holds_all_clear_then_waits_on_the_partial_picture)
{
    ENDING_FIXTURE f;
    M_EndingInit(&f);
    f.session.rank = SESSION_EXTRA_RANK;
    f.extra_unlocked = true;
    f.assets.images.images[ENDING_IMAGE_EXTRA_CLEAR].width = 320;
    f.assets.images.images[ENDING_IMAGE_EXTRA_CLEAR].height = 160;
    M_EndingBegin(&f);
    INPUT_SAMPLE input = { .shot = true };
    for (unsigned i = 0; i < 100; i++) {
        Wait_VSync();
        CHECK(!M_Update(&input, false, 0).complete);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video->pages[0][0], ENDING_IMAGE_ALL_CLEAR + 1);
    CHECK(!M_Update(&input, false, 0).complete);
    CHECK_EQ_INT(g_Palette->tone, 0);
    for (unsigned i = 0; i < 35; i++) {
        Wait_VSync();
        CHECK(!M_Update(&input, false, 0).complete);
    }
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (unsigned i = 0; i < 149; i++) {
        Wait_VSync();
        CHECK(!M_Update(&input, false, 0).complete);
        CHECK_EQ_INT(g_Video->pages[0][0], ENDING_IMAGE_ALL_CLEAR + 1);
    }
    Wait_VSync();
    CHECK(!M_Update(&input, false, 0).complete);
    CHECK_EQ_INT(g_Video->pages[0][0], ENDING_IMAGE_EXTRA_CLEAR + 1);
    CHECK_EQ_INT(g_Video->pages[0][320], ENDING_IMAGE_ALL_CLEAR + 1);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640], ENDING_IMAGE_ALL_CLEAR + 1);
    CHECK_EQ_INT(M_Songs(), 0);
    input.shot = false;
    for (unsigned i = 0; i < 4; i++) {
        Wait_VSync();
        CHECK(!M_Update(&input, false, 0).complete);
    }
    input.shot = true;
    for (unsigned i = 0; i < 2; i++) {
        Wait_VSync();
        CHECK(!M_Update(&input, false, 0).complete);
    }
    for (unsigned i = 0; i < 86; i++) {
        Wait_VSync();
        CHECK_EQ_INT(M_Update(&input, false, 0).complete, i == 85);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video->pages[0][0], ENDING_IMAGE_EXTRA_CLEAR + 1);
    Arena_Free(&f.arena);
}

TEST(extra_without_normal_clear_markers_skips_the_finish_pictures)
{
    ENDING_FIXTURE f;
    M_EndingInit(&f);
    f.session.rank = SESSION_EXTRA_RANK;
    for (size_t i = 0; i < 16; i++) {
        f.assets.title_palette[i] = (GFX_COLOR) { 0x22, 0x44, 0x66, 255 };
    }
    TestPalette_FillColors(255);
    M_EndingBegin(&f);
    const INPUT_SAMPLE input = {};
    for (unsigned i = 0; i < 100; i++) {
        Wait_VSync();
        CHECK_EQ_INT(M_Update(&input, false, 0).complete, i == 99);
    }
    CHECK_EQ_INT(g_Video->pages[0][0], 0);
    Palette_SetTone(50);
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->palette[i].red, 17);
        CHECK_EQ_INT(g_Video->palette[i].green, 34);
        CHECK_EQ_INT(g_Video->palette[i].blue, 51);
    }
    Arena_Free(&f.arena);
}

TEST(credits_reach_the_verdict_with_music_or_fallback)
{
    for (size_t mode = 0; mode < 2; mode++) {
        ENDING_FIXTURE f;
        M_EndingInit(&f);
        const bool music = mode != 0;
        M_EndingBegin(&f);
        const INPUT_SAMPLE input = { .shot = true };
        CHECK(!M_Update(&input, music, UINT16_MAX).complete);
        size_t accepted = 0;
        size_t credits = 0;
        while (!M_VerdictShown() && accepted < 15000) {
            Wait_VSync();
            accepted++;
            credits += M_Songs() == 2;
            CHECK(!M_Update(&input, music, UINT16_MAX).complete);
            if (M_Songs() == 2 && !M_VerdictShown()) {
                const uint16_t counter = g_WaitVSync->count1;
                const VIDEO before = *g_Video;
                CHECK(!M_Update(&input, !music, 0).complete);
                CHECK(memcmp(&before, g_Video, sizeof(before)) == 0);
                CHECK_EQ_INT(g_WaitVSync->count1, counter);
            }
        }
        CHECK(M_VerdictShown());
        CHECK_EQ_INT(accepted, music ? 2496 : 4080);
        CHECK_EQ_INT(credits, music ? 699 : 2283);
        CHECK_EQ_INT(g_WaitVSync->count2, accepted);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(g_DrawGrcg->mode, 0);
        CHECK_EQ_INT(M_Songs(), 2);
        Arena_Free(&f.arena);
    }
}

TEST(both_stories_cover_all_shot_branches_with_fast_forward)
{
    for (size_t route = 0; route < 2; route++) {
        for (uint8_t shot = 0; shot < 3; shot++) {
            size_t elapsed[2];
            for (size_t fast = 0; fast < 2; fast++) {
                ENDING_FIXTURE f;
                M_EndingInit(&f);
                M_QuarterImages(&f, 0, 4);
                f.session.shot_type = shot;
                f.session.continues_used = route == 0 ? 2 : 0;
                const SESSION before = f.session;
                M_EndingBegin(&f);
                const INPUT_SAMPLE input = { .shot = fast != 0 };
                CHECK(!M_Update(&input, fast != 0, UINT16_MAX).complete);
                size_t accepted = 0;
                for (size_t tick = 0; tick < 15000 && M_Songs() < 2; tick++) {
                    Wait_VSync();
                    accepted++;
                    CHECK(!M_Update(&input, fast != 0, UINT16_MAX).complete);
                    if (M_Songs() < 2) {
                        CHECK(
                            !M_Update(&input, fast != 0, UINT16_MAX).complete);
                    }
                }
                elapsed[fast] = accepted;
                CHECK_EQ_INT(g_WaitVSync->count2, accepted);
                CHECK(
                    memcmp(&g_Program.run.session, &before, sizeof(before))
                    == 0);
                CHECK_EQ_INT(M_Songs(), 2);
                CHECK_EQ_INT(M_Song(), MUSIC_ENDING);
                CHECK_EQ_INT(g_Video->drawing_page, 0);
                CHECK_EQ_INT(g_Video->visible_page, 0);
                CHECK_EQ_INT(
                    g_Video->pages[0][100 * 640 + 160],
                    route == 0 ? (shot == 0 ? 3 : 3 + shot) : 5 + shot);
                Arena_Free(&f.arena);
            }
            CHECK(elapsed[1] < elapsed[0]);
        }
    }
}

static ENDING_FIXTURE *M_VerdictInit(void)
{
    ENDING_FIXTURE *const f = Mem_Alloc(sizeof(*f));
    M_EndingInit(f);
    f->session.score = 123400;
    f->session.frame = 1234;
    for (size_t step = 0; step < ENDING_REVEAL_STEPS; step++) {
        for (size_t y = 0; y < 16; y++) {
            f->assets.masks.rows[step][y] = UINT16_MAX;
        }
    }
    return f;
}

static void M_VerdictFree(ENDING_FIXTURE *const f)
{
    Arena_Free(&f->arena);
    Mem_Free(f);
}

TEST(verdict_runs_all_rows_with_counter_waits_and_separate_skill_reveals)
{
    ENDING_FIXTURE *const f = M_VerdictInit();
    M_RunToVerdict(f);
    const SESSION session = f->session;
    const uint16_t start = g_WaitVSync->count2;
    const INPUT_SAMPLE none = {};
    const INPUT_SAMPLE ok = { .ok = true };
    uint16_t accepted = 0;
    for (size_t tick = 0; tick < 1509 + 6; tick++) {
        Wait_VSync();
        accepted++;
        CHECK(!M_Update(&none, false, 0).complete);
        CHECK(!M_Update(&none, false, 0).complete);
    }
    bool done = false;
    for (size_t tick = 0; tick < 200 && !done; tick++) {
        Wait_VSync();
        accepted++;
        done = M_Update(&ok, false, 0).complete;
        CHECK_EQ_INT(M_Update(&ok, false, 0).complete, done);
    }
    CHECK(done);
    CHECK_EQ_INT(accepted, 1603);
    CHECK_EQ_INT(g_WaitVSync->count1, 88);
    CHECK_EQ_INT(g_WaitVSync->count2, (uint16_t)(start + accepted));
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK(memcmp(&session, &g_Program.run.session, sizeof(session)) == 0);
    CHECK(M_Update(nullptr, false, 0).complete);
    M_VerdictFree(f);
}

TEST(
    verdict_confirmation_preserves_two_frame_pairs_and_ignores_unmapped_wait_keys)
{
    ENDING_FIXTURE *const f = M_VerdictInit();
    M_RunToVerdict(f);
    INPUT_SAMPLE sample = { .shot = true };
    for (size_t i = 0; i < 1509; i++) {
        Wait_VSync();
        CHECK(!M_Update(&sample, false, 0).complete);
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    for (size_t i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!M_Update(&sample, false, 0).complete);
        CHECK_EQ_INT(g_WaitVSync->count1, i % 2 == 0 ? 1 : 0);
    }
    sample = (INPUT_SAMPLE) { .space = true, .up = true, .q = true };
    for (size_t i = 0; i < 12; i++) {
        Wait_VSync();
        CHECK(!M_Update(&sample, false, 0).complete);
    }
    sample.extra_group_0 = true;
    Wait_VSync();
    CHECK(!M_Update(&sample, false, 0).complete);
    Wait_VSync();
    CHECK(!M_Update(&sample, false, 0).complete);
    CHECK_EQ_INT(g_WaitVSync->count1, 2);
    for (size_t i = 0; i < 86; i++) {
        Wait_VSync();
        CHECK_EQ_INT(M_Update(&sample, false, 0).complete, i == 85);
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 88);
    M_VerdictFree(f);
}

// Runs to the verdict's key wait with one-pixel titles, a blank picture and
// one-character labels.
static ENDING_FIXTURE *M_VerdictRows(const int32_t score, const int16_t skill)
{
    ENDING_FIXTURE *const f = M_VerdictInit();
    f->session.score = score;
    f->session.skill = skill;
    PI_IMAGE *const image = &f->assets.images.images[ENDING_IMAGE_VERDICT];
    memset(image->pixels, 0, VIDEO_VISIBLE_SIZE);
    image->pixels[0] = ENDING_IMAGE_VERDICT + 1;
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        f->assets.labels.text[i].count = 1;
    }
    for (size_t i = 0; i < 12; i++) {
        f->title_masks[i][0] = (uint16_t)(0x8000u >> i);
        f->title_glyphs[i] = (DRAW_TEXT_GLYPH) { f->title_masks[i], true };
        f->titles[i] = f->lines[0];
        f->titles[i].glyphs = &f->title_glyphs[i];
        f->titles[i].count = 1;
    }
    f->assets.verdict[ENDING_STORY_GOOD] =
        (ENDING_TEXT_SCRIPT) { f->titles, 12 };
    for (size_t i = 0; i < 256; i++) {
        f->assets.gaiji.rows[i][0] = (uint16_t)((i << 8) | i);
    }
    memset(f->assets.gaiji.rows[0xcf], 0, sizeof(f->assets.gaiji.rows[0xcf]));
    M_RunToVerdict(f);
    const INPUT_SAMPLE none = {};
    for (size_t tick = 0; tick < 1509 + 6; tick++) {
        Wait_VSync();
        CHECK(!M_Update(&none, false, 0).complete);
    }
    return f;
}

TEST(verdict_score_suppresses_zero_and_skill_keeps_the_77_title)
{
    ENDING_FIXTURE *f = M_VerdictRows(0, 77);
    for (size_t x = 192; x < 320; x++) {
        CHECK_EQ_INT(g_Video->pages[0][128 * 640 + x], 0);
    }
    M_VerdictFree(f);
    const int16_t skills[] = { INT16_MIN, 0,  9,  10, 69,  70,       76,
                               77,        78, 80, 99, 100, INT16_MAX };
    const uint8_t choices[] = { 11, 11, 11, 10, 5, 4, 4, 3, 4, 2, 1, 0, 0 };
    for (size_t i = 0; i < ARRAY_SIZE(skills); i++) {
        f = M_VerdictRows(123400, skills[i]);
        // The verdict's weight 2 widens each dot one pixel left.
        for (size_t x = 240; x < 256; x++) {
            const size_t dot = 240 + choices[i];
            CHECK_EQ_INT(
                g_Video->pages[0][288 * 640 + x],
                x == dot || x + 1 == dot ? 15 : 0);
        }
        M_VerdictFree(f);
    }
}

static RESULT M_FontFailure(
    void *const context, const FONTS_CHARACTER *const character,
    uint16_t rows[16])
{
    (*(size_t *)context)++;
    return FAIL("Synthetic font failure");
}

TEST(failed_cache_load_clears_all_views_and_leaves_the_group_to_its_owner)
{
    ARENA arena;
    Arena_Init(&arena, "ending failure", 16384);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    ENDING_ASSETS assets;
    memset(&assets, 0xa5, sizeof(assets));
    size_t calls = 0;
    const FONTS_GLYPH_LOADER font = { M_FontFailure, &calls };
    const ENDING_ASSETS empty = {};
    CHECK(!Result_Ignore(
        Ending_Load(files, &font, Arena_Allocator(&arena), &assets)));
    CHECK(memcmp(&assets, &empty, sizeof(assets)) == 0);
    CHECK_EQ_INT(calls, 1);
    Vfs_Destroy(files);
    Arena_Free(&arena);
}

typedef struct {
    size_t calls;
    size_t fail_at;
} FONT;

static RESULT M_Font(
    void *const context, const FONTS_CHARACTER *const character,
    uint16_t rows[16])
{
    FONT *const font = context;
    font->calls++;
    FAIL_IF(font->calls == font->fail_at, "Missing ending glyph");
    for (size_t y = 0; y < 16; y++) {
        rows[y] = 0x8001;
    }
    return OK;
}

TEST(ending_records_own_text_and_masks_and_ignore_padding)
{
    ARENA arena;
    Arena_Init(&arena, "ending text records", 8192);
    uint8_t bytes[92] = { 0x82, 0xa0, 'A', 'B' };
    for (size_t i = 46; i < 90; i += 2) {
        bytes[i] = 0x82;
        bytes[i + 1] = 0xa2;
    }
    bytes[44] = bytes[45] = bytes[90] = bytes[91] = 0xff;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    FONT state = {};
    const FONTS_GLYPH_LOADER font = { M_Font, &state };
    ENDING_TEXT_SCRIPT script;
    CHECK(Result_Ignore(Scripts_LoadEndingStory(
        &reader, &font, Arena_Allocator(&arena), &script)));
    CHECK_EQ_INT(Reader_Tell(&reader), sizeof(bytes));
    Reader_Close(&reader);
    memset(bytes, 0, sizeof(bytes));
    CHECK_EQ_INT(script.count, 2);
    CHECK_EQ_INT(state.calls, 25);
    CHECK(strcmp(script.lines[0].cells.text, "あAB") == 0);
    CHECK_EQ_INT(script.lines[0].count, 3);
    CHECK_EQ_INT(script.lines[1].count, 22);
    CHECK_EQ_INT(script.lines[1].cells.characters[21].source_end, 44);
    CHECK_EQ_INT(script.lines[0].glyphs[0].rows[0], 0x8001);
    CHECK_EQ_INT(script.lines[0].glyphs[1].rows[0], 0x8000);
    Arena_Free(&arena);
}

TEST(ending_records_reject_invalid_lengths_text_and_font_failures)
{
    uint8_t bytes[4646] = {};
    const size_t sizes[] = { 0, 45, 47, sizeof(bytes), 46, 92 };
    for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
        ARENA arena;
        Arena_Init(&arena, "invalid ending text", 8192);
        memset(bytes, 0, sizeof(bytes));
        FONT state = {};
        if (i == 4) {
            bytes[43] = 0x82;
            memset(bytes, 'A', 43);
        } else if (i == 5) {
            bytes[0] = bytes[46] = 'A';
            state.fail_at = 2;
        }
        const FONTS_GLYPH_LOADER font = { M_Font, &state };
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizes[i], nullptr);
        ENDING_TEXT_SCRIPT script = { .count = 9 };
        CHECK(!Result_Ignore(Scripts_LoadEndingStory(
            &reader, &font, Arena_Allocator(&arena), &script)));
        CHECK(script.lines == nullptr);
        CHECK_EQ_INT(script.count, 0);
        Reader_Close(&reader);
        Arena_Free(&arena);
    }
}

TEST(ending_labels_decode_the_built_in_text_masks_and_rank_strings)
{
    ARENA arena;
    Arena_Init(&arena, "ending labels", 65536);
    FONT state = {};
    const FONTS_GLYPH_LOADER font = { M_Font, &state };
    ENDING_LABELS labels;
    CHECK(Result_Ignore(
        Scripts_LoadEndingLabels(&font, Arena_Allocator(&arena), &labels)));
    CHECK(state.calls > 0);
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        CHECK(labels.text[i].count > 0);
        CHECK(labels.text[i].glyphs != nullptr);
    }
    for (size_t rank = 0; rank < 4; rank++) {
        CHECK_EQ_INT(labels.ranks[rank][7], 0);
    }
    CHECK_EQ_INT(labels.ranks[0][0], 0xcf);
    Arena_Free(&arena);

    Arena_Init(&arena, "ending labels fail", 65536);
    state = (FONT) { .fail_at = 1 };
    CHECK(!Result_Ignore(
        Scripts_LoadEndingLabels(&font, Arena_Allocator(&arena), &labels)));
    CHECK(labels.text[0].glyphs == nullptr);
    Arena_Free(&arena);
}

TEST(verdict_titles_keep_padding_and_the_preceding_story_suffix)
{
    uint8_t story[14 * 46];
    uint8_t titles[12 * 46];
    memset(story, 'Z', sizeof(story));
    memset(titles, 'A', sizeof(titles));
    for (size_t i = 0; i < 12; i++) {
        titles[i * 46 + 44] = '\r';
        titles[i * 46 + 45] = '\n';
    }
    ARENA arena;
    Arena_Init(&arena, "verdict title overlay", 1024 * 1024);
    READER previous;
    READER next;
    Reader_OpenBuffer(&previous, story, sizeof(story), nullptr);
    Reader_OpenBuffer(&next, titles, sizeof(titles), nullptr);
    FONT state = {};
    const FONTS_GLYPH_LOADER font = { M_Font, &state };
    ENDING_TEXT_SCRIPT script;
    CHECK(Result_Ignore(Scripts_LoadEndingVerdict(
        &previous, &next, &font, Arena_Allocator(&arena), &script)));
    CHECK_EQ_INT(Reader_Remaining(&previous), 0);
    CHECK_EQ_INT(Reader_Remaining(&next), 0);
    Reader_Close(&previous);
    Reader_Close(&next);
    memset(story, 0, sizeof(story));
    memset(titles, 0, sizeof(titles));
    CHECK_EQ_INT(script.count, 12);
    CHECK_EQ_INT(script.lines[11].count, 3 * 46);
    CHECK_EQ_INT(script.lines[11].cells.text[43], 'A');
    CHECK_EQ_INT(script.lines[11].cells.text[44], '\r');
    CHECK_EQ_INT(script.lines[11].cells.text[45], '\n');
    CHECK_EQ_INT(script.lines[11].cells.text[46], 'Z');
    CHECK_EQ_INT(script.lines[11].cells.text[3 * 46], 0);
    CHECK_EQ_INT(script.lines[11].glyphs[46].rows[0], 0x8000);
    Reader_OpenBuffer(&previous, story, 46, nullptr);
    Reader_OpenBuffer(&next, titles, sizeof(titles), nullptr);
    CHECK(!Result_Ignore(Scripts_LoadEndingVerdict(
        &previous, &next, &font, Arena_Allocator(&arena), &script)));
    CHECK(script.lines == nullptr);
    CHECK_EQ_INT(script.count, 0);
    Reader_Close(&previous);
    Reader_Close(&next);
    Arena_Free(&arena);
}

typedef struct {
    const char *path;
    uint8_t *bytes;
    size_t size;
} FILE_ENTRY;

typedef struct {
    VFS_SOURCE base;
    FILE_ENTRY files[ENDING_IMAGE_COUNT + ENDING_COLOR_COUNT];
    TEST_ALLOCATOR *readers;
    int32_t failure;
} SOURCE;

typedef struct {
    uint8_t bytes[64];
    size_t size;
    size_t bits;
} PI_BUILDER;

static const char *const m_Names[] = {
    "ed01.pi",   "ed02.pi",   "ed03.pi",   "ed04.pi",   "ed05.pi",
    "ed06.pi",   "ed07.pi",   "ed08.pi",   "ed09.pi",   "all.pi",
    "but.pi",    "extra.pi",  "ed06b.rgb", "ed06c.rgb", "ed07a.rgb",
    "ed07b.rgb", "ed08a.rgb", "ed08b.rgb", "ed08c.rgb", "ed03a.rgb",
};

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const SOURCE *const data = (const SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(data->files); i++) {
        if (strcmp(data->files[i].path, path) == 0) {
            return true;
        }
    }
    return false;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    SOURCE *const data = (SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(data->files); i++) {
        if (strcmp(data->files[i].path, path) != 0) {
            continue;
        }
        FAIL_IF((int32_t)i == data->failure, "Synthetic open failure");
        const FILE_ENTRY *const entry = &data->files[i];
        uint8_t *const bytes =
            Allocator_Alloc(&data->readers->allocator, entry->size);
        memcpy(bytes, entry->bytes, entry->size);
        Reader_OpenOwnedBuffer(
            out, bytes, entry->size, &data->readers->allocator, nullptr);
        return OK;
    }
    return FAIL("Unknown resource");
}

static void M_Close(VFS_SOURCE *const source)
{
    SOURCE *const data = (SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(data->files); i++) {
        Mem_Free(data->files[i].bytes);
    }
    Mem_Free(data);
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static void M_Bits(PI_BUILDER *const image, const char *const bits)
{
    for (const char *p = bits; *p != '\0'; p++) {
        if (image->bits % 8 == 0) {
            image->bytes[image->size++] = 0;
        }
        if (*p == '1') {
            image->bytes[image->size - 1] |= 0x80 >> (image->bits % 8);
        }
        image->bits++;
    }
}

static FILE_ENTRY M_Image(const size_t id, const bool wrong_size)
{
    const uint16_t width = wrong_size ? 2
        : id == 10                    ? 288
        : id == 11                    ? 320
                                      : 640;
    const uint16_t height = wrong_size ? 1 : id >= 10 ? 160 : 400;
    PI_BUILDER image = { .bytes = { 'P', 'i', 0x1a, 0, 0x80, 1, 2, 4, 'P', 'C',
                                    '9', '8', 0, 0 },
                         .size = 18 };
    image.bytes[14] = (uint8_t)(width >> 8);
    image.bytes[15] = (uint8_t)width;
    image.bytes[16] = (uint8_t)(height >> 8);
    image.bytes[17] = (uint8_t)height;
    M_Bits(&image, "01111100100");
    const uint32_t pairs = (uint32_t)width * height / 2;
    int32_t exponent = 0;
    for (uint32_t rest = pairs; rest > 1; rest >>= 1) {
        M_Bits(&image, "1");
        exponent++;
    }
    M_Bits(&image, "0");
    for (int32_t bit = exponent - 1; bit >= 0; bit--) {
        M_Bits(&image, (pairs & (1u << bit)) != 0 ? "1" : "0");
    }
    uint8_t *const bytes = Mem_Alloc(image.size);
    memcpy(bytes, image.bytes, image.size);
    return (FILE_ENTRY) { m_Names[id], bytes, image.size };
}

static SOURCE *M_Source(TEST_ALLOCATOR *const readers)
{
    SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = "synthetic ending";
    source->readers = readers;
    source->failure = -1;
    for (size_t i = 0; i < ENDING_IMAGE_COUNT; i++) {
        source->files[i] = M_Image(i, false);
    }
    for (size_t i = ENDING_IMAGE_COUNT; i < ARRAY_SIZE(source->files); i++) {
        uint8_t *const bytes = Mem_Alloc(53);
        for (size_t j = 0; j < 53; j++) {
            bytes[j] = (uint8_t)(j + i);
        }
        source->files[i] = (FILE_ENTRY) { m_Names[i], bytes, 53 };
    }
    return source;
}

static VFS *M_Mount(SOURCE *const source)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &source->base, 0);
    return files;
}

TEST(images_and_color_bytes_outlive_the_namespace_and_release_exact_sizes)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&owned);
    SOURCE *const source = M_Source(&readers);
    source->files[12].size = 0;
    source->files[13].size = 3;
    VFS *const files = M_Mount(source);
    ENDING_IMAGES images;
    CHECK(Result_Ignore(Pictures_LoadEnding(files, &owned.allocator, &images)));
    Vfs_Destroy(files);
    CHECK_EQ_INT(readers.live_blocks, 0);
    CHECK_EQ_INT(readers.size_errors, 0);
    CHECK_EQ_INT(owned.live_blocks, 12);
    for (size_t i = 0; i < ENDING_IMAGE_COUNT; i++) {
        const PI_IMAGE *const image = &images.images[i];
        CHECK_EQ_INT(image->width, i == 10 ? 288 : i == 11 ? 320 : 640);
        CHECK_EQ_INT(image->height, i >= 10 ? 160 : 400);
        for (size_t j = 0; j < (size_t)image->width * image->height; j++) {
            CHECK_EQ_INT(image->pixels[j], j % 2 == 0 ? 1 : 14);
        }
    }
    CHECK_EQ_INT(images.colors[0].size, 0);
    CHECK_EQ_INT(images.colors[1].size, 3);
    for (size_t i = 2; i < ENDING_COLOR_COUNT; i++) {
        CHECK_EQ_INT(images.colors[i].size, 48);
        CHECK_EQ_INT(images.colors[i].bytes[47], 47 + 12 + i);
    }
    for (size_t i = 0; i < ENDING_IMAGE_COUNT; i++) {
        const PI_IMAGE *const image = &images.images[i];
        Allocator_Free(
            &owned.allocator, image->pixels,
            (size_t)image->width * image->height);
    }
    CHECK_EQ_INT(owned.live_blocks, 0);
    CHECK_EQ_INT(owned.size_errors, 0);
}

TEST(all_open_decode_and_dimension_failures_release_partial_images)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&owned);
    for (int32_t failure = 0; failure < 44; failure++) {
        SOURCE *const source = M_Source(&readers);
        if (failure < 20) {
            source->failure = failure;
        } else if (failure < 32) {
            source->files[failure - 20].size = 2;
        } else {
            const size_t id = failure - 32;
            Mem_Free(source->files[id].bytes);
            source->files[id] = M_Image(id, true);
        }
        VFS *const files = M_Mount(source);
        ENDING_IMAGES images;
        CHECK(!Result_Ignore(
            Pictures_LoadEnding(files, &owned.allocator, &images)));
        const uint8_t *const bytes = (const uint8_t *)&images;
        for (size_t i = 0; i < sizeof(images); i++) {
            CHECK_EQ_INT(bytes[i], 0);
        }
        CHECK_EQ_INT(owned.live_blocks, 0);
        CHECK_EQ_INT(readers.live_blocks, 0);
        Vfs_Destroy(files);
    }
    CHECK_EQ_INT(owned.size_errors, 0);
    CHECK_EQ_INT(readers.size_errors, 0);
}
