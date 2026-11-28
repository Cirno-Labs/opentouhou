#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_sprites.h"
#include "th02/assets/pictures.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"
#include "th02/ending/assets.h"
#include "th02/screens/ending.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

typedef struct {
    ARENA arena;

    ENDING_ASSETS assets;
    DRAW_TEXT lines[94];
    DRAW_TEXT_GLYPH glyphs[22];
    TRAM_CHARACTER characters[22];
    uint16_t rows[16];
    STORY_MUSIC songs[2];
    size_t song_count;
    TH02_SESSION session;
    bool extra_unlocked;
} ENDING_FIXTURE;

static void M_EndingMusic(void *const context, const STORY_MUSIC song)
{
    ENDING_FIXTURE *const f = context;
    CHECK(f->song_count < ARRAY_SIZE(f->songs));
    if (f->song_count < ARRAY_SIZE(f->songs)) {
        f->songs[f->song_count++] = song;
    }
}

static void M_EndingInit(ENDING_FIXTURE *const f)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    Text_InitRam();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(f, 0, sizeof(*f));
    Arena_Init(&f->arena, "Ending owner test", 8 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&f->arena);
    Video_Init(allocator);
    Draw_ClipReset();
    Palette_Init();
    g_VSync.count2 = 65500;
    PatternBank_Init(&f->assets.title, allocator);
    uint8_t title[16 * 32];
    memset(title, 7, sizeof(title));
    for (uint16_t slot = 0; slot < 60; slot++) {
        CHECK(Result_Ignore(
            PatternBank_Put(&f->assets.title, slot, 16, 32, title, 0)));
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

static void M_EndingBegin(ENDING_FIXTURE *const f)
{
    Ending_Begin(&f->assets, &f->session, M_EndingMusic, f, f->extra_unlocked);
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
        memcpy(displayed, g_Video.palette, sizeof(displayed));
        M_EndingBegin(&f);
        CHECK(memcmp(displayed, g_Video.palette, sizeof(displayed)) == 0);
        const TH02_INPUT input = {};
        for (unsigned i = 0; i < 99; i++) {
            Wait_VSync();
            CHECK(!Ending_Update(&input, false, 0));
            CHECK(memcmp(displayed, g_Video.palette, sizeof(displayed)) == 0);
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
        const TH02_SESSION saved = f.session;
        M_EndingBegin(&f);
        TH02_INPUT input = { .shot = true };
        CHECK(!Ending_Update(&input, false, 0));
        for (size_t frame = 0; frame < 99; frame++) {
            Wait_VSync();
            CHECK(!Ending_Update(&input, false, 0));
        }
        bool done = false;
        size_t frame;
        for (frame = 99; frame < 15000 && !done; frame++) {
            Wait_VSync();
            input.shot = frame % 8 >= 4;
            done = Ending_Update(&input, route != 0, UINT16_MAX);
        }
        CHECK(done);
        CHECK_EQ_INT(frame, ENDING_FRAMES[route]);
        CHECK_EQ_INT(f.song_count, 2);
        CHECK_EQ_INT(f.songs[0], STORY_MUSIC_INTRO);
        CHECK_EQ_INT(f.songs[1], STORY_MUSIC_CREDITS);
        CHECK_EQ_INT(g_VSync.count2, (uint16_t)(65500 + frame));
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(g_Video.pages[0][0], 0);
        CHECK_EQ_INT(g_Video.drawing_page, 0);
        CHECK_EQ_INT(g_Video.visible_page, 0);
        CHECK(memcmp(&saved, &f.session, sizeof(saved)) == 0);
        CHECK(Ending_Update(nullptr, false, 0));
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
    TH02_INPUT input = { .shot = true };
    for (unsigned i = 0; i < 100; i++) {
        Wait_VSync();
        CHECK(!Ending_Update(&input, false, 0));
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video.pages[0][0], ENDING_IMAGE_ALL_CLEAR + 1);
    CHECK(!Ending_Update(&input, false, 0));
    CHECK_EQ_INT(g_Palette->tone, 0);
    for (unsigned i = 0; i < 35; i++) {
        Wait_VSync();
        CHECK(!Ending_Update(&input, false, 0));
    }
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (unsigned i = 0; i < 149; i++) {
        Wait_VSync();
        CHECK(!Ending_Update(&input, false, 0));
        CHECK_EQ_INT(g_Video.pages[0][0], ENDING_IMAGE_ALL_CLEAR + 1);
    }
    Wait_VSync();
    CHECK(!Ending_Update(&input, false, 0));
    CHECK_EQ_INT(g_Video.pages[0][0], ENDING_IMAGE_EXTRA_CLEAR + 1);
    CHECK_EQ_INT(g_Video.pages[0][320], ENDING_IMAGE_ALL_CLEAR + 1);
    CHECK_EQ_INT(g_Video.pages[0][160 * 640], ENDING_IMAGE_ALL_CLEAR + 1);
    CHECK_EQ_INT(f.song_count, 0);
    input.shot = false;
    for (unsigned i = 0; i < 4; i++) {
        Wait_VSync();
        CHECK(!Ending_Update(&input, false, 0));
    }
    input.shot = true;
    for (unsigned i = 0; i < 2; i++) {
        Wait_VSync();
        CHECK(!Ending_Update(&input, false, 0));
    }
    for (unsigned i = 0; i < 86; i++) {
        Wait_VSync();
        CHECK_EQ_INT(Ending_Update(&input, false, 0), i == 85);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video.pages[0][0], ENDING_IMAGE_EXTRA_CLEAR + 1);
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
    const TH02_INPUT input = {};
    for (unsigned i = 0; i < 100; i++) {
        Wait_VSync();
        CHECK_EQ_INT(Ending_Update(&input, false, 0), i == 99);
    }
    CHECK_EQ_INT(g_Video.pages[0][0], 0);
    Palette_SetTone(50);
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video.palette[i].red, 17);
        CHECK_EQ_INT(g_Video.palette[i].green, 34);
        CHECK_EQ_INT(g_Video.palette[i].blue, 51);
    }
    Arena_Free(&f.arena);
}

typedef struct {
    ENDING_ASSETS assets;
    DRAW_TEXT_GLYPH glyph;
    TRAM_CHARACTER character;
    uint16_t rows[16];
} CREDITS_FIXTURE;

static void M_CreditsInit(CREDITS_FIXTURE *const f)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(f, 0, sizeof(*f));
    Video_Init(&g_HeapAllocator);
    Draw_ClipReset();
    Palette_Init();
    Wait_BeginProgram();
    g_VSync.count1 = 65534;
    g_VSync.count2 = 65530;
    PatternBank_Init(&f->assets.title, &g_HeapAllocator);
    uint8_t pixels[16 * 32];
    for (uint16_t i = 0; i < 55; i++) {
        memset(pixels, (int)(i / 5 + 1), sizeof(pixels));
        CHECK(Result_Ignore(
            PatternBank_Put(&f->assets.title, i, 16, 32, pixels, 0)));
    }
    f->rows[0] = 0x8000;
    f->glyph = (DRAW_TEXT_GLYPH) { f->rows, true };
    f->character.source_end = 2;
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        f->assets.labels.text[i].glyphs = &f->glyph;
        f->assets.labels.text[i].count = 1;
        f->assets.labels.text[i].cells.characters = &f->character;
    }
    f->assets.images.allocator = g_HeapAllocator;
    for (size_t i = ENDING_IMAGE_CREDITS_1; i <= ENDING_IMAGE_CREDITS_3; i++) {
        PI_IMAGE *const image = &f->assets.images.images[i];
        image->width = 640;
        image->height = 400;
        image->pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
        for (size_t y = 0; y < 400; y++) {
            for (size_t x = 0; x < 640; x++) {
                image->pixels[y * 640 + x] =
                    (uint8_t)(1 + i + x / 320 + y / 200 * 2);
            }
        }
    }
    Ending_BeginCredits(&f->assets);
}

static void M_CreditsFree(CREDITS_FIXTURE *const f)
{
    Pictures_FreeEnding(&f->assets.images);
    PatternBank_Reset(&f->assets.title);
    Mem_Free(g_Video.pages[0]);
}

TEST(credits_complete_with_music_or_fallback)
{
    for (size_t mode = 0; mode < 2; mode++) {
        CREDITS_FIXTURE f;
        M_CreditsInit(&f);
        const bool music = mode != 0;
        const TH02_INPUT input = { .shot = true };
        CHECK_EQ_INT(g_VSync.count1, 65534);
        CHECK(!Ending_UpdateCredits(&input, music, UINT16_MAX));
        CHECK_EQ_INT(g_VSync.count1, 0);
        size_t accepted = 0;
        bool done = false;
        while (!done && accepted < 2200) {
            Wait_VSync();
            accepted++;
            done = Ending_UpdateCredits(&input, music, UINT16_MAX);
            if (!done) {
                const uint16_t counter = g_VSync.count1;
                const VIDEO before = g_Video;
                CHECK(!Ending_UpdateCredits(&input, !music, 0));
                CHECK(memcmp(&before, &g_Video, sizeof(before)) == 0);
                CHECK_EQ_INT(g_VSync.count1, counter);
            }
        }
        CHECK(done);
        CHECK_EQ_INT(accepted, music ? 598 : 2083);
        CHECK_EQ_INT(g_VSync.count2, (uint16_t)(65530 + accepted));
        CHECK_EQ_INT(g_Video.drawing_page, 0);
        CHECK_EQ_INT(g_Video.visible_page, 0);
        CHECK_EQ_INT(g_Grcg->mode, 0);
        CHECK_EQ_INT(g_Palette->tone, 0);
        for (size_t i = 0; i < 16; i++) {
            CHECK_EQ_INT(g_Video.palette[i].red, 0);
            CHECK_EQ_INT(g_Video.palette[i].green, 0);
            CHECK_EQ_INT(g_Video.palette[i].blue, 0);
        }
        CHECK_EQ_INT(g_Video.pages[0][100 * 640 + 32], 11);
        CHECK_EQ_INT(g_Video.pages[1][0], 8);
        CHECK(Ending_UpdateCredits(nullptr, false, 0));
        M_CreditsFree(&f);
    }
}

TEST(active_music_polls_only_after_a_frame_and_fixes_each_gate_mode)
{
    CREDITS_FIXTURE f;
    M_CreditsInit(&f);
    const TH02_INPUT input = {};
    CHECK(!Ending_UpdateCredits(&input, true, 5));
    for (size_t i = 0; i < 9; i++) {
        Wait_VSync();
        CHECK(!Ending_UpdateCredits(&input, false, 5));
        CHECK_EQ_INT(g_VSync.count1, 0);
    }
    CHECK(!Ending_UpdateCredits(&input, false, 6));
    CHECK(g_Video.pages[0][184 * 640 + 432] != 1);
    Wait_VSync();
    CHECK(!Ending_UpdateCredits(&input, false, 6));
    CHECK_EQ_INT(g_Video.pages[0][184 * 640 + 432], 1);
    M_CreditsFree(&f);
}

typedef struct {
    ENDING_ASSETS assets;
    DRAW_TEXT lines[94];
    DRAW_TEXT_GLYPH glyphs[22];
    TRAM_CHARACTER characters[22];
    uint16_t rows[16];
    STORY_MUSIC songs[2];
    size_t song_count;
} STORY_FIXTURE;

static void M_StoryMusic(void *const context, const STORY_MUSIC song)
{
    STORY_FIXTURE *const f = context;
    CHECK(f->song_count < 2);
    if (f->song_count < 2) {
        f->songs[f->song_count++] = song;
    }
}

static void M_StoryInit(
    STORY_FIXTURE *const f, const TH02_SESSION *const session)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(f, 0, sizeof(*f));
    Video_Init(&g_HeapAllocator);
    Draw_ClipReset();
    Palette_Init();
    Wait_BeginProgram();
    g_VSync.count1 = 65534;
    g_VSync.count2 = 65530;
    f->rows[0] = 0x8000;
    for (size_t i = 0; i < 22; i++) {
        f->glyphs[i] = (DRAW_TEXT_GLYPH) { f->rows, true };
        f->characters[i].source_end = (uint16_t)((i + 1) * 2);
    }
    for (size_t i = 0; i < 94; i++) {
        f->lines[i].glyphs = f->glyphs;
        f->lines[i].count = 22;
        f->lines[i].cells.characters = f->characters;
    }
    f->assets.story[ENDING_STORY_BAD] = (ENDING_TEXT_SCRIPT) { f->lines, 51 };
    f->assets.story[ENDING_STORY_GOOD] = (ENDING_TEXT_SCRIPT) { f->lines, 94 };
    f->assets.images.allocator = g_HeapAllocator;
    for (size_t i = 0; i < 5; i++) {
        PI_IMAGE *const image = &f->assets.images.images[i];
        image->width = 640;
        image->height = 400;
        image->pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
        for (size_t y = 0; y < 400; y++) {
            for (size_t x = 0; x < 640; x++) {
                image->pixels[y * 640 + x] =
                    (uint8_t)(1 + i + x / 320 + y / 200 * 2);
            }
        }
    }
    Ending_BeginStory(&f->assets, session, M_StoryMusic, f);
}

TEST(both_stories_cover_all_shot_branches_with_counter_wrap_and_fast_forward)
{
    for (size_t route = 0; route < 2; route++) {
        for (uint8_t shot = 0; shot < 3; shot++) {
            size_t elapsed[2];
            for (size_t fast = 0; fast < 2; fast++) {
                TH02_SESSION session = { .shot_type = shot,
                                         .continues_used = route == 0 ? 2 : 0 };
                const TH02_SESSION before = session;
                STORY_FIXTURE f;
                M_StoryInit(&f, &session);
                CHECK_EQ_INT(g_VSync.count1, 65534);
                CHECK_EQ_INT(f.song_count, 0);
                const TH02_INPUT input = { .shot = fast != 0 };
                CHECK(!Ending_UpdateStory(&input, fast != 0, UINT16_MAX));
                size_t accepted = 0;
                bool done = false;
                for (size_t tick = 0; tick < 15000 && !done; tick++) {
                    Wait_VSync();
                    accepted++;
                    done = Ending_UpdateStory(&input, fast != 0, UINT16_MAX);
                    if (!done) {
                        CHECK(
                            !Ending_UpdateStory(&input, fast != 0, UINT16_MAX));
                    }
                }
                CHECK(done);
                elapsed[fast] = accepted;
                CHECK_EQ_INT(g_VSync.count2, (uint16_t)(65530 + accepted));
                CHECK(memcmp(&session, &before, sizeof(session)) == 0);
                CHECK_EQ_INT(f.song_count, 2);
                CHECK_EQ_INT(f.songs[0], STORY_MUSIC_INTRO);
                CHECK_EQ_INT(f.songs[1], STORY_MUSIC_CREDITS);
                CHECK_EQ_INT(g_Video.drawing_page, 0);
                CHECK_EQ_INT(g_Video.visible_page, 0);
                CHECK_EQ_INT(g_Palette->tone, 100);
                CHECK_EQ_INT(g_Grcg->mode, 0);
                CHECK_EQ_INT(
                    g_Video.pages[0][100 * 640 + 36],
                    route == 0 ? (shot == 0 ? 3 : 3 + shot) : 5 + shot);
                CHECK_EQ_INT(g_Video.pages[0][100 * 640 + 352], 0);
                CHECK(Ending_UpdateStory(nullptr, false, 0));
                Pictures_FreeEnding(&f.assets.images);
                Mem_Free(g_Video.pages[0]);
            }
            CHECK(elapsed[1] < elapsed[0]);
        }
    }
}

typedef struct {
    ARENA arena;

    TH02_SESSION session;
    ENDING_ASSETS assets;
} VERDICT_FIXTURE;

static void M_VerdictInit(VERDICT_FIXTURE *const fixture)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "verdict", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    Video_Init(allocator);
    Draw_ClipReset();
    Palette_Init();
    Palette_SetToneQuiet(0);
    Wait_BeginProgram();
    g_VSync.count1 = 65534;
    g_VSync.count2 = 65530;
    fixture->session.score = 123400;
    fixture->session.skill = 77;
    fixture->session.frame = 1234;
    PI_IMAGE *const image =
        &fixture->assets.images.images[ENDING_IMAGE_VERDICT];
    image->width = 640;
    image->height = 400;
    image->pixels = Allocator_Alloc(allocator, VIDEO_VISIBLE_SIZE);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        image->pixels[i] = (uint8_t)(i % 16);
    }
    for (size_t i = 0; i < 16; i++) {
        image->palette[i] = (GFX_COLOR) { i * 17, 255 - i * 17, i * 7, 255 };
    }
    uint16_t *const rows = Allocator_AllocZ(allocator, 16 * sizeof(*rows));
    rows[0] = 0x8000;
    DRAW_TEXT_GLYPH *const glyph = Allocator_Alloc(allocator, sizeof(*glyph));
    *glyph = (DRAW_TEXT_GLYPH) { rows, true };
    TRAM_CHARACTER *const character =
        Allocator_AllocZ(allocator, sizeof(*character));
    character->source_end = 2;
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        fixture->assets.labels.text[i].glyphs = glyph;
        fixture->assets.labels.text[i].count = 1;
        fixture->assets.labels.text[i].cells.characters = character;
    }
    DRAW_TEXT *const titles = Allocator_AllocZ(allocator, 12 * sizeof(*titles));
    for (size_t i = 0; i < 12; i++) {
        titles[i].glyphs = glyph;
        titles[i].count = 1;
        titles[i].cells.characters = character;
    }
    fixture->assets.verdict[ENDING_STORY_GOOD] =
        (ENDING_TEXT_SCRIPT) { titles, 12 };
    for (size_t step = 0; step < ENDING_REVEAL_STEPS; step++) {
        for (size_t y = 0; y < 16; y++) {
            fixture->assets.masks.rows[step][y] = UINT16_MAX;
        }
    }
    Ending_BeginVerdict(
        &fixture->assets, &fixture->session, ENDING_STORY_GOOD, 0x2f);
}

TEST(verdict_runs_all_rows_with_counter_waits_and_separate_skill_reveals)
{
    VERDICT_FIXTURE *const fixture = Mem_Alloc(sizeof(*fixture));
    M_VerdictInit(fixture);
    const TH02_SESSION session = fixture->session;
    const TH02_INPUT none = {};
    const TH02_INPUT ok = { .ok = true };
    CHECK_EQ_INT(g_VSync.count1, 65534);
    CHECK(!Ending_UpdateVerdict(&none));
    CHECK_EQ_INT(g_VSync.count1, 65534);
    uint16_t accepted = 0;
    for (size_t tick = 0; tick < 1509 + 6; tick++) {
        Wait_VSync();
        accepted++;
        CHECK(!Ending_UpdateVerdict(&none));
        CHECK(!Ending_UpdateVerdict(&none));
    }
    bool done = false;
    for (size_t tick = 0; tick < 200 && !done; tick++) {
        Wait_VSync();
        accepted++;
        done = Ending_UpdateVerdict(&ok);
        CHECK_EQ_INT(Ending_UpdateVerdict(&ok), done);
    }
    CHECK(done);
    CHECK_EQ_INT(accepted, 1603);
    CHECK_EQ_INT(g_VSync.count1, 88);
    CHECK_EQ_INT(g_VSync.count2, (uint16_t)(65530u + accepted));
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    CHECK(memcmp(&session, &fixture->session, sizeof(session)) == 0);
    CHECK(Ending_UpdateVerdict(nullptr));
    Arena_Free(&fixture->arena);
    Mem_Free(fixture);
}

TEST(
    verdict_confirmation_preserves_two_frame_pairs_and_ignores_unmapped_wait_keys)
{
    VERDICT_FIXTURE *const fixture = Mem_Alloc(sizeof(*fixture));
    M_VerdictInit(fixture);
    TH02_INPUT sample = { .shot = true };
    CHECK(!Ending_UpdateVerdict(&sample));
    for (size_t i = 0; i < 1509; i++) {
        Wait_VSync();
        CHECK(!Ending_UpdateVerdict(&sample));
    }
    CHECK_EQ_INT(g_VSync.count1, 0);
    for (size_t i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!Ending_UpdateVerdict(&sample));
        CHECK_EQ_INT(g_VSync.count1, i % 2 == 0 ? 1 : 0);
    }
    sample = (TH02_INPUT) { .space = true, .up = true, .q = true };
    for (size_t i = 0; i < 12; i++) {
        Wait_VSync();
        CHECK(!Ending_UpdateVerdict(&sample));
    }
    sample.extra_group_0 = true;
    Wait_VSync();
    CHECK(!Ending_UpdateVerdict(&sample));
    Wait_VSync();
    CHECK(!Ending_UpdateVerdict(&sample));
    CHECK_EQ_INT(g_VSync.count1, 2);
    for (size_t i = 0; i < 86; i++) {
        Wait_VSync();
        CHECK_EQ_INT(Ending_UpdateVerdict(&sample), i == 85);
    }
    CHECK_EQ_INT(g_VSync.count1, 88);
    Arena_Free(&fixture->arena);
    Mem_Free(fixture);
}

static RESULT M_FontFailure(
    void *const context, const DRAW_TEXT_CHARACTER *const character,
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
    const DRAW_TEXT_FONT font = { M_FontFailure, &calls };
    const ENDING_ASSETS empty = {};
    CHECK(!Result_Ignore(
        EndingAssets_Load(files, &font, Arena_Allocator(&arena), &assets)));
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
    void *const context, const DRAW_TEXT_CHARACTER *const character,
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

static DRAW_TEXT M_Line(ARENA *const arena)
{
    uint8_t bytes[] = { 0x82, 0xa0, 0x82, 0xa2 };
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    FONT state = {};
    const DRAW_TEXT_FONT font = { M_Font, &state };
    DRAW_TEXT line;
    CHECK(Result_Ignore(Fields_ReadGlyphs(
        &reader, sizeof(bytes), &font, Arena_Allocator(arena), &line)));
    Reader_Close(&reader);
    return line;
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
    const DRAW_TEXT_FONT font = { M_Font, &state };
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
        const DRAW_TEXT_FONT font = { M_Font, &state };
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

TEST(ending_reveal_keeps_delays_and_clear_separate_from_input_requests)
{
    for (int fast = 0; fast < 2; fast++) {
        for (int held = 0; held < 2; held++) {
            ARENA arena;
            Arena_Init(&arena, "ending reveal", 1024 * 1024);
            DRAW_TEXT line = M_Line(&arena);
            Video_Init(Arena_Allocator(&arena));
            memset(g_Video.pages[1], 3, VIDEO_PAGE_SIZE);
            Video_AccessPage(1);
            Draw_ClipReset();
            Draw_ChargerInit();

            ENDING_TEXT text;
            Ending_BeginText(&text, &line, 144, 332, 4, 6, 0x2f, fast != 0);
            const TH02_INPUT sample = { .shot = held != 0 };
            ENDING_TEXT_EVENT event = Ending_StepText(&text, nullptr);
            size_t inputs = 0;
            size_t delays = 0;
            while (event.wait != ENDING_TEXT_DONE) {
                if (event.wait == ENDING_TEXT_INPUT) {
                    inputs++;
                    event = Ending_StepText(&text, &sample);
                    if (inputs == 1) {
                        CHECK_EQ_INT(g_Video.pages[1][332 * 640 + 144], 15);
                        CHECK_EQ_INT(g_Video.pages[1][332 * 640 + 160], 3);
                    }
                } else {
                    CHECK_EQ_INT(event.wait, ENDING_TEXT_DELAY);
                    if (fast != 0 && held != 0) {
                        CHECK_EQ_INT(event.frames, delays == 0 ? 2 : 0);
                    } else {
                        CHECK_EQ_INT(event.frames, delays < 2 ? 6 : 2);
                    }
                    delays++;
                    event = Ending_StepText(&text, nullptr);
                }
            }
            CHECK_EQ_INT(inputs, 22);
            CHECK_EQ_INT(delays, fast != 0 && held != 0 ? 21 : 22);
            CHECK_EQ_INT(text.keys, held != 0 ? GAME_KEY_SHOT : 0);
            for (size_t y = 332; y < 348; y++) {
                for (size_t x = 144; x < 496; x++) {
                    if (fast != 0) {
                        CHECK_EQ_INT(g_Video.pages[1][y * 640 + x], 0);
                    }
                }
            }
            CHECK_EQ_INT(g_Video.pages[1][331 * 640 + 144], 3);
            CHECK_EQ_INT(g_Video.pages[1][332 * 640 + 496], 3);
            CHECK_EQ_INT(g_Video.pages[0][332 * 640 + 144], 0);
            CHECK_EQ_INT(g_Video.drawing_page, 1);
            CHECK_EQ_INT(g_Grcg->mode, 0);
            CHECK_EQ_INT(g_Grcg->tiles[0], fast != 0 ? 0 : 255);
            CHECK_EQ_INT(
                Ending_StepText(&text, nullptr).wait, ENDING_TEXT_DONE);
            Arena_Free(&arena);
        }
    }
}

TEST(empty_reveal_still_requests_twenty_holds)
{
    ENDING_TEXT text;
    const DRAW_TEXT line = {};
    Ending_BeginText(&text, &line, 0, 0, 0, 0, 0, false);
    const TH02_INPUT sample = {};
    CHECK_EQ_INT(Ending_StepText(&text, nullptr).wait, ENDING_TEXT_INPUT);
    for (size_t i = 0; i < 20; i++) {
        const ENDING_TEXT_EVENT event = Ending_StepText(&text, &sample);
        CHECK_EQ_INT(event.wait, ENDING_TEXT_DELAY);
        CHECK_EQ_INT(event.frames, 2);
        CHECK_EQ_INT(
            Ending_StepText(&text, nullptr).wait,
            i == 19 ? ENDING_TEXT_DONE : ENDING_TEXT_INPUT);
    }
}

TEST(ending_labels_decode_the_built_in_text_masks_and_rank_strings)
{
    ARENA arena;
    Arena_Init(&arena, "ending labels", 65536);
    FONT state = {};
    const DRAW_TEXT_FONT font = { M_Font, &state };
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
    const DRAW_TEXT_FONT font = { M_Font, &state };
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
    Pictures_FreeEnding(&images);
    Pictures_FreeEnding(&images);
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

TEST(drawing_and_palette_changes_are_separate_and_keep_live_state)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&owned);
    VFS *const files = M_Mount(M_Source(&readers));
    ENDING_IMAGES images;
    CHECK(Result_Ignore(Pictures_LoadEnding(files, &owned.allocator, &images)));
    Vfs_Destroy(files);
    Video_Init(&g_HeapAllocator);
    g_Video.drawing_page = 1;
    g_Video.visible_page = 0;
    Video_SetSplit(200, 1234, 5678);
    Draw_ClipReset();

    Draw_ChargerInit();

    GFX_COLOR initial[16];
    memcpy(initial, g_Video.palette, sizeof(initial));
    for (size_t id = 0; id < ENDING_IMAGE_COUNT; id++) {
        memset(g_Video.pages[0], 3, VIDEO_PAGE_SIZE * 2);
        images.images[id].transparent = 14;
        images.images[id].x = images.images[id].y = 16;
        Ending_DrawImage(&images, (ENDING_IMAGE)id);
        CHECK(memcmp(initial, g_Video.palette, sizeof(initial)) == 0);
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(g_Video.pages[0][i], 3);
            const size_t x = i % 640;
            const size_t y = i / 640;
            const bool drawn = x < (size_t)images.images[id].width
                && y < (size_t)images.images[id].height;
            CHECK_EQ_INT(
                g_Video.pages[1][i], drawn ? (x % 2 == 0 ? 1 : 14) : 3);
        }
    }

    Palette_Init();
    Palette_SetToneQuiet(76);
    Ending_ApplyImagePalette(&images, ENDING_IMAGE_CREDITS_3);
    TestPalette_FillColors(0x23);
    images.colors[0].size = 3;
    memcpy(images.colors[0].bytes, (uint8_t[]) { 2, 0x1a, 0xe2 }, 3);
    Ending_RecolorImage(&images, ENDING_COLOR_CREDITS_1_B);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0x22);
    CHECK_EQ_INT(g_Palette->colors[0][1], 0xba);
    CHECK_EQ_INT(g_Palette->colors[0][2], 0xe2);
    CHECK_EQ_INT(g_Palette->colors[1][0], 0x33);
    CHECK_EQ_INT(g_Palette->tone, 76);
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Video.first_lines, 200);
    CHECK_EQ_INT(g_Video.first_address, 1234);
    CHECK_EQ_INT(g_Video.second_address, 5678);
    Pictures_FreeEnding(&images);
    Mem_Free(g_Video.pages[0]);
    CHECK_EQ_INT(owned.live_blocks, 0);
}

static void M_Fill(void)
{
    for (size_t page = 0; page < 2; page++) {
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            g_Video.pages[page][i] =
                (uint8_t)((i * 7 + i / 640 + page * 3) & 15);
        }
    }
}

TEST(staging_can_keep_the_previous_palette_until_the_credits_change)
{
    Video_Init(&g_HeapAllocator);
    M_Fill();
    g_Video.visible_page = 0;
    Video_SetSplit(200, 1234, 5678);
    Draw_ClipReset();
    Draw_ChargerInit();
    Draw_ChargerLoadTile(0, 1);
    Draw_ChargerLoadTile(1, 2);
    Draw_ChargerLoadTile(2, 3);
    Draw_ChargerLoadTile(3, 4);

    ENDING_IMAGES images = {};
    PI_IMAGE *const image = &images.images[ENDING_IMAGE_CREDITS_2];
    image->width = 640;
    image->height = 400;
    image->pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        image->pixels[i] = (uint8_t)(i % 16);
    }
    for (size_t i = 0; i < 16; i++) {
        image->palette[i] = (GFX_COLOR) { i * 17, 255 - i * 17, 0, 255 };
    }

    Palette_Init();
    Palette_SetToneQuiet(76);
    const PALETTE_STATE before = *g_Palette;
    GFX_COLOR dac[16];
    memcpy(dac, g_Video.palette, sizeof(dac));
    Ending_DrawStage(&images, ENDING_IMAGE_CREDITS_2, false);
    CHECK(memcmp(&before, g_Palette, sizeof(before)) == 0);
    CHECK(memcmp(dac, g_Video.palette, sizeof(dac)) == 0);
    CHECK(memcmp(g_Video.pages[1], image->pixels, VIDEO_VISIBLE_SIZE) == 0);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video.pages[0][i], (i * 7 + i / 640) & 15);
        if (i >= VIDEO_VISIBLE_SIZE) {
            CHECK_EQ_INT(g_Video.pages[1][i], (i * 7 + i / 640 + 3) & 15);
        }
    }
    Ending_DrawStage(&images, ENDING_IMAGE_CREDITS_2, true);
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Palette->colors[i][0], i * 17);
        CHECK_EQ_INT(g_Palette->colors[i][1], 255 - i * 17);
        CHECK_EQ_INT(g_Palette->colors[i][2], 0);
    }
    CHECK_EQ_INT(g_Palette->tone, 76);
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Video.first_lines, 200);
    CHECK_EQ_INT(g_Video.first_address, 1234);
    CHECK_EQ_INT(g_Video.second_address, 5678);
    CHECK(memcmp(g_Grcg->tiles, (uint8_t[]) { 1, 2, 3, 4 }, 4) == 0);
    Mem_Free(image->pixels);
    Mem_Free(g_Video.pages[0]);
}

TEST(quarter_and_row_copies_read_mutable_page_one_and_leave_latched_tiles)
{
    Video_Init(&g_HeapAllocator);
    M_Fill();
    Video_SetSplit(200, 1234, 5678);
    Draw_ClipReset();

    Draw_ChargerInit();

    uint8_t *const expected = Mem_Alloc(VIDEO_PAGE_SIZE * 2);
    memcpy(expected, g_Video.pages[0], VIDEO_PAGE_SIZE * 2);
    GFX_COLOR dac[16];
    memcpy(dac, g_Video.palette, sizeof(dac));
    for (size_t step = 0; step < 108; step++) {
        const uint8_t quarter = (uint8_t)(step % 4);
        const int16_t rows = step < 8 ? 200 : step < 104 ? 2 : 0;
        const int16_t source_top = step < 8 ? 0 : (int16_t)((step * 7) % 199);
        const int16_t left = step % 2 == 0 ? 160 : 32;
        const int16_t top = 100;
        g_Video.drawing_page = g_Video.visible_page = (uint8_t)(step % 2);
        Draw_ChargerSetColor(13);
        uint8_t *const source_page = expected + VIDEO_PAGE_SIZE;
        const size_t source = ((quarter / 2) * 200 + source_top) * VIDEO_WIDTH
            + (quarter % 2) * 320;
        source_page[source] ^= 15;
        g_Video.pages[1][source] ^= 15;
        for (int16_t row = 0; row < rows; row++) {
            memcpy(
                expected + (top + row) * VIDEO_WIDTH + left,
                source_page + source + row * VIDEO_WIDTH, 320);
        }
        Ending_CopyQuarter(left, top, quarter, source_top, rows);
        CHECK(memcmp(expected, g_Video.pages[0], VIDEO_PAGE_SIZE * 2) == 0);
        CHECK_EQ_INT(g_Grcg->mode, 0);
        for (uint8_t plane = 0; plane < 4; plane++) {
            uint8_t bits = (13 & (1 << plane)) != 0 ? 255 : 0;
            if (rows != 0) {
                bits = 0;
                for (size_t bit = 0; bit < 8; bit++) {
                    const size_t pixel =
                        source + (rows - 1) * VIDEO_WIDTH + 304 + bit;
                    if ((source_page[pixel] & (1 << plane)) != 0) {
                        bits |= (uint8_t)(0x80 >> bit);
                    }
                }
            }
            CHECK_EQ_INT(g_Grcg->tiles[plane], bits);
        }
        CHECK_EQ_INT(g_Video.drawing_page, rows == 0 ? step % 2 : 0);
        CHECK_EQ_INT(g_Video.visible_page, step % 2);
        CHECK_EQ_INT(g_Video.first_lines, 200);
        CHECK_EQ_INT(g_Video.first_address, 1234);
        CHECK_EQ_INT(g_Video.second_address, 5678);
        CHECK(memcmp(dac, g_Video.palette, sizeof(dac)) == 0);
    }
    Mem_Free(expected);
    Mem_Free(g_Video.pages[0]);
}

TEST(verdict_score_suppresses_zero_and_skill_keeps_the_77_title)
{
    Video_Init(&g_HeapAllocator);
    Draw_ClipReset();
    Draw_ChargerInit();

    ENDING_LABELS labels = {};
    const uint16_t mask[16] = { 0x8000 };
    const DRAW_TEXT_GLYPH glyph = { mask, true };
    const TRAM_CHARACTER character = { .source_end = 2 };
    DRAW_TEXT titles[12] = {};
    uint16_t title_masks[12][16] = {};
    DRAW_TEXT_GLYPH title_glyphs[12];
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        labels.text[i].glyphs = &glyph;
        labels.text[i].count = 1;
        labels.text[i].cells.characters = &character;
    }
    for (size_t i = 0; i < 12; i++) {
        title_masks[i][0] = (uint16_t)(0x8000u >> i);
        title_glyphs[i] = (DRAW_TEXT_GLYPH) { title_masks[i], true };
        titles[i].glyphs = &title_glyphs[i];
        titles[i].count = 1;
        titles[i].cells.characters = &character;
    }
    const ENDING_TEXT_SCRIPT script = { titles, 12 };
    GAIJI gaiji = {};
    for (size_t i = 0; i < 256; i++) {
        gaiji.rows[i][0] = (uint16_t)((i << 8) | i);
    }
    memset(gaiji.rows[0xcf], 0, sizeof(gaiji.rows[0xcf]));
    TH02_SESSION session = {};
    Ending_DrawVerdictRow(&labels, &script, &gaiji, &session, 1, 15);
    for (size_t x = 192; x < 320; x++) {
        CHECK_EQ_INT(g_Video.pages[0][128 * 640 + x], 0);
    }
    session.score = -1;
    Ending_DrawVerdictRow(&labels, &script, &gaiji, &session, 1, 15);
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 0, 128 * 80 + 304 / 8), 0x9f);
    const int16_t skills[] = { INT16_MIN, 0,  9,  10, 69,  70,       76,
                               77,        78, 80, 99, 100, INT16_MAX };
    const uint8_t choices[] = { 11, 11, 11, 10, 5, 4, 4, 3, 4, 2, 1, 0, 0 };
    for (size_t i = 0; i < ARRAY_SIZE(skills); i++) {
        memset(g_Video.pages[0], 0, VIDEO_PAGE_SIZE);
        session.skill = skills[i];
        const TH02_SESSION before = session;
        Ending_DrawVerdictRow(&labels, &script, &gaiji, &session, 6, 15);
        CHECK(memcmp(&session, &before, sizeof(session)) == 0);
        for (size_t x = 240; x < 256; x++) {
            CHECK_EQ_INT(
                g_Video.pages[0][288 * 640 + x],
                x == (size_t)(240 + choices[i]) ? 15 : 0);
        }
    }
    Mem_Free(g_Video.pages[0]);
}

TEST(reveal_masks_copy_native_bit_order_from_verdict_sheet)
{
    VFS *const vfs = Th02Test_Sprites();
    ENDING_REVEAL_MASKS masks;
    CHECK(IS_OK(Ending_LoadRevealMasks(vfs, &masks)));
    CHECK_EQ_INT(masks.rows[0][0], 0xaaaa);
    CHECK_EQ_INT(masks.rows[0][1], 0x5555);
    CHECK_EQ_INT(masks.rows[2][0], 0xcccc);
    Vfs_Destroy(vfs);
}

TEST(missing_verdict_sheet_leaves_masks_empty)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    ENDING_REVEAL_MASKS masks;
    memset(&masks, 0xa5, sizeof(masks));
    CHECK(!Result_Ignore(Ending_LoadRevealMasks(vfs, &masks)));
    const ENDING_REVEAL_MASKS empty = {};
    CHECK(memcmp(&masks, &empty, sizeof(masks)) == 0);
    Vfs_Destroy(vfs);
}

TEST(reveal_reads_live_page_one_and_preserves_pixels_outside_each_mask)
{
    Video_Init(&g_HeapAllocator);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();
    Draw_ChargerInit();
    Draw_ChargerSetPlanes(1);
    Draw_ChargerLoadTile(0, 1);
    Draw_ChargerLoadTile(1, 2);
    Draw_ChargerLoadTile(2, 3);
    Draw_ChargerLoadTile(3, 4);

    ENDING_REVEAL_MASKS masks;
    for (size_t y = 0; y < 16; y++) {
        masks.rows[0][y] = 0xaaaa;
        masks.rows[1][y] = 0x4444;
        masks.rows[2][y] = 0x1111;
    }
    GFX_COLOR before_dac[16];
    memcpy(before_dac, g_Video.palette, sizeof(before_dac));
    ENDING_REVEAL reveal;
    Ending_BeginReveal(&reveal, &masks, 608, 384, 2);
    for (size_t step = 0; step < ENDING_REVEAL_STEPS; step++) {
        memset(g_Video.pages[1], (int)step + 1, VIDEO_PAGE_SIZE);
        Video_AccessPage(1);
        CHECK(!Ending_StepReveal(&reveal));
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            const size_t x = i % VIDEO_WIDTH;
            const size_t y = i / VIDEO_WIDTH;
            uint8_t expected = 0;
            if (x >= 608 && y >= 384 && y < 400) {
                if (x % 2 == 0) {
                    expected = 1;
                } else if (x % 4 == 1 && step >= 1) {
                    expected = 2;
                } else if (x % 4 == 3 && step >= 2) {
                    expected = 3;
                }
            }
            CHECK_EQ_INT(g_Video.pages[0][i], expected);
            CHECK_EQ_INT(g_Video.pages[1][i], step + 1);
        }
        CHECK_EQ_INT(g_Video.drawing_page, 0);
        CHECK_EQ_INT(g_Video.visible_page, 1);
        CHECK_EQ_INT(g_Video.first_lines, 123);
        CHECK_EQ_INT(g_Video.first_address, 456);
        CHECK_EQ_INT(g_Video.second_address, 789);
        CHECK_EQ_INT(g_Grcg->mode, 0);
        for (size_t plane = 0; plane < 4; plane++) {
            CHECK_EQ_INT(g_Grcg->tiles[plane], 0);
        }
        CHECK(memcmp(g_Video.palette, before_dac, sizeof(before_dac)) == 0);
    }
    Draw_ChargerSetColor(7);
    Draw_ChargerSetPlanes(1);
    Video_AccessPage(1);
    CHECK(Ending_StepReveal(&reveal));
    CHECK(Ending_StepReveal(&reveal));
    CHECK_EQ_INT(g_Grcg->mode, 0xce);
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    Mem_Free(g_Video.pages[0]);
}

TEST(empty_reveal_keeps_pages_and_charger_but_still_has_three_waits)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    Draw_ClipReset();
    Draw_ChargerInit();
    Draw_ChargerSetPlanes(1);
    Draw_ChargerLoadTile(0, 1);
    Draw_ChargerLoadTile(1, 2);
    Draw_ChargerLoadTile(2, 3);
    Draw_ChargerLoadTile(3, 4);
    const GRCG before = *g_Grcg;

    const ENDING_REVEAL_MASKS masks = {};
    ENDING_REVEAL reveal;
    Ending_BeginReveal(&reveal, &masks, 640, 384, 0);
    for (size_t step = 0; step < ENDING_REVEAL_STEPS; step++) {
        CHECK(!Ending_StepReveal(&reveal));
        CHECK_EQ_INT(g_Video.drawing_page, 1);
        CHECK(memcmp(g_Grcg, &before, sizeof(*g_Grcg)) == 0);
    }
    CHECK(Ending_StepReveal(&reveal));
    CHECK(memcmp(g_Grcg, &before, sizeof(*g_Grcg)) == 0);
    Mem_Free(g_Video.pages[0]);
}

TEST(rotation_finishes_after_twenty_waits_and_keeps_the_live_page_and_clip)
{
    Video_Init(&g_HeapAllocator);
    M_Fill();
    Video_AccessPage(1);
    Video_ShowPage(0);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();
    Draw_ChargerInit();
    Draw_ChargerSetPlanes(1);
    Draw_ChargerLoadTile(0, 1);
    Draw_ChargerLoadTile(1, 2);
    Draw_ChargerLoadTile(2, 3);
    Draw_ChargerLoadTile(3, 4);

    Palette_Init();
    Palette_SetToneQuiet(73);
    const PALETTE_STATE before = *g_Palette;
    GFX_COLOR dac[16];
    memcpy(dac, g_Video.palette, sizeof(dac));
    ENDING_ROTATION rotation;
    Ending_BeginRotation(&rotation, 252, 41);
    CHECK_EQ_INT(g_Video.pages[1][0], 3);
    CHECK_EQ_INT(g_Grcg->mode, 0xce);
    for (size_t step = 0; step < 20; step++) {
        CHECK(!Ending_StepRotation(&rotation));
        CHECK_EQ_INT(g_Grcg->mode, 0xc0);
        CHECK(
            memcmp(g_Palette->colors, before.colors, sizeof(g_Palette->colors))
            == 0);
        CHECK_EQ_INT(g_Palette->tone, 73);
        CHECK(memcmp(dac, g_Video.palette, sizeof(dac)) == 0);
    }
    CHECK(Ending_StepRotation(&rotation));
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    for (size_t plane = 0; plane < 4; plane++) {
        CHECK_EQ_INT(g_Grcg->tiles[plane], 255);
    }
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        for (size_t x = 0; x <= 384; x++) {
            const bool edge = ((x == 28 || x == 356) && y >= 96 && y <= 304)
                || ((y == 96 || y == 304) && x >= 28 && x <= 356);
            CHECK_EQ_INT(g_Video.pages[1][y * VIDEO_WIDTH + x], edge ? 15 : 0);
        }
    }
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video.pages[0][i], (i * 7 + i / 640) & 15);
        if (i >= VIDEO_VISIBLE_SIZE) {
            CHECK_EQ_INT(g_Video.pages[1][i], (i * 7 + i / 640 + 3) & 15);
        }
    }
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Video.first_lines, 123);
    CHECK_EQ_INT(g_Video.first_address, 456);
    CHECK_EQ_INT(g_Video.second_address, 789);
    Draw_ChargerSetColor(7);
    Draw_ChargerSetPlanes(1);
    Palette_SetToneQuiet(12);
    CHECK(Ending_StepRotation(&rotation));
    CHECK_EQ_INT(g_Grcg->mode, 0xce);
    CHECK_EQ_INT(g_Palette->tone, 12);
    Mem_Free(g_Video.pages[0]);
}
