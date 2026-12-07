#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/name_entry.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/scenes/name_entry.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

typedef struct {
    VFS_SOURCE source;
    uint8_t *bytes;
    size_t size;
    unsigned writes;
    bool fail;
} SCORE_FILE;

typedef struct {
    NAME_ENTRY_ASSETS assets;
    SESSION *session;
    TEXT_GLYPH gaiji[256];
    SCORE_FILE original;
    SCORE_FILE user;
    VFS *data;
    VFS *files;
    unsigned baseline_writes;
    bool active;
    bool begun;
} FIXTURE;

static VFS *m_OriginalFiles;
static VFS *m_UserFiles;

VFS *Shell_GetFiles(void)
{
    return m_OriginalFiles;
}

VFS *Shell_GetUserFiles(void)
{
    return m_UserFiles;
}

static RESULT M_Load(VFS *const original, VFS *const user)
{
    m_OriginalFiles = original;
    m_UserFiles = user;
    return HighScores_Load();
}

static void M_Flush(void)
{
    CHECK(Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR));
}

static bool M_LoadList(const CHARACTER character, const uint8_t rank)
{
    const bool recreated = HighScores_LoadList(character, rank);
    M_Flush();
    return recreated;
}

static void M_Save(void)
{
    HighScores_QueueSave();
    M_Flush();
}

static const TEXT_GLYPH m_Notice = { .rows = { 0x2000 }, .advance = 16 };
static char m_Audio[16];
static size_t m_AudioCount;
static int8_t m_Fade;

static void M_Audio(const char event)
{
    CHECK(m_AudioCount + 1 < sizeof(m_Audio));
    m_Audio[m_AudioCount++] = event;
    m_Audio[m_AudioCount] = 0;
}

void Audio_StopSong(void)
{
    M_Audio('s');
}

RESULT Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_NAME);
    M_Audio('n');
    return OK;
}

void Audio_FadeSong(const int8_t speed)
{
    m_Fade = speed;
}

void Audio_StartSong(void)
{
    M_Audio('p');
}

static bool M_Contains(const VFS_SOURCE *const source, const char *path)
{
    return ((const SCORE_FILE *)source)->bytes != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    const SCORE_FILE *const file = (const SCORE_FILE *)source;
    Reader_OpenBuffer(out, file->bytes, file->size, path);
    return OK;
}

static RESULT M_Write(
    VFS_SOURCE *const source, const char *path, const void *const bytes,
    const size_t size)
{
    SCORE_FILE *const file = (SCORE_FILE *)source;
    file->writes++;
    FAIL_IF(file->fail, "Authored name_entry save failure");
    Mem_Free(file->bytes);
    file->bytes = Mem_Dup(bytes, size);
    file->size = size;
    return OK;
}

static void M_Close(VFS_SOURCE *const source)
{
    Mem_Free(((SCORE_FILE *)source)->bytes);
}

static const VFS_SOURCE_FUNCS m_ReadOnly = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static const VFS_SOURCE_FUNCS m_Writable = {
    .contains = M_Contains,
    .open = M_Open,
    .write = M_Write,
    .close = M_Close,
};

static void M_Init(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    m_AudioCount = 0;
    m_Audio[0] = 0;
    f->original.source = (VFS_SOURCE) {
        .name = "authored empty original",
        .funcs = &m_ReadOnly,
    };
    f->user.source = (VFS_SOURCE) {
        .name = "authored name_entry user file",
        .funcs = &m_Writable,
    };
    f->data = Vfs_Create(&g_HeapAllocator);
    f->files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(f->data, "", &f->original.source, 0);
    Vfs_MountSource(f->files, "", &f->user.source, 0);
    CHECK(Result_Ignore(M_Load(f->data, f->files)));
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    HighScores_BeginProcess(PROGRAM_ENDING);
    M_LoadList(CHARACTER_REIMU, 1);
    const uint8_t score[8] = { [7] = 1 };
    CHECK_EQ_INT(
        Saves_InsertScore(
            &HighScores_Edit()->first, score, STAGE_ONE, END_SEQUENCE_SCORE),
        0);
    for (uint8_t index = 0; index < 8; index++) {
        HighScores_Edit()->first.names[0][index] = 0xbb;
    }
    M_Save();
    HighScores_EndProcess();
    const SETTINGS settings = {
        .rank = 1,
        .lives = 3,
        .bombs = 2,
        .turbo = true,
    };
    Session_Init(&settings);
    f->session = TestSession_Edit();
    Session_BeginNormal(CHARACTER_REIMU, SHOT_A);
    RUN_STATISTICS statistics = {};
    memcpy(statistics.score, score, 8);
    Session_EndGameplay(&statistics, END_SEQUENCE_SCORE);
    HighScores_BeginProcess(PROGRAM_ENDING);
    f->baseline_writes = f->user.writes;
    f->assets.background = (PI_IMAGE) {
        .width = VIDEO_WIDTH,
        .height = VIDEO_HEIGHT,
        .pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE),
    };
    memset((void *)f->assets.background.pixels, 6, VIDEO_VISIBLE_SIZE);
    f->assets.numerals = (BFNT) {
        .width = 16,
        .height = 16,
        .count = 20,
        .bits_per_pixel = 4,
        .has_palette = true,
        .pixels = Mem_Alloc(20 * 256),
    };
    for (unsigned image = 0; image < 20; image++) {
        memset(
            (uint8_t *)f->assets.numerals.pixels + image * 256,
            image < 10 ? 3 : 12, 256);
    }
    f->assets.numerals.palette[6] = (GFX_COLOR) { 0xf0, 0x80, 0x20, 255 };
    f->assets.slow_notice = (FONTS_TEXT) { &m_Notice, 1 };
    for (unsigned glyph = 0; glyph < 256; glyph++) {
        f->gaiji[glyph].advance = 16;
        f->gaiji[glyph].rows[0] = glyph == 0xaa ? 0x4000 : 0x8000;
    }
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Text_SetFont(nullptr, f->gaiji);
    Palette_Init(Video_SetDac);
    Wait_BeginApplication();
    Wait_BeginProgram();
}

static void M_Begin(FIXTURE *const f)
{
    fake_Assets.name_entry = f->assets;
    memcpy(fake_Assets.opening.gaiji, f->gaiji, sizeof(f->gaiji));
    f->active = true;
    f->begun = false;
}

// Runs one step of the scene with sample: its begin, which runs its first
// update, then updates. Fails when it shut the program down; completes
// when it opened the next screen.
static RESULT M_Update(
    FIXTURE *const f, const INPUT_SAMPLE *const sample, bool *const complete)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(sample);
    if (f->begun) {
        g_SceneNameEntry.update();
    } else {
        f->begun = true;
        CHECK(Result_Ignore(g_SceneNameEntry.begin(SCENE_NAME_ENTRY)));
    }
    const bool notified = fake_Scene.notifies > 0;
    const bool failed = notified && fake_Scene.event == SCENE_EVENT_SHUTDOWN;
    *complete = notified && !failed;
    return failed ? FAIL("Name entry scene shut down") : OK;
}

static bool M_Step(FIXTURE *const f, const INPUT_SAMPLE sample)
{
    bool complete;
    CHECK(Result_Ignore(M_Update(f, &sample, &complete)));
    M_Flush();
    Wait_VSync();
    return complete;
}

static void M_Editing(FIXTURE *const f)
{
    M_Begin(f);
    for (unsigned edge = 0; edge < 100; edge++) {
        CHECK(!M_Step(f, (INPUT_SAMPLE) {}));
        if (g_Text->attributes[18][23] == (TEXT_GREEN | TEXT_REVERSE)) {
            CHECK_EQ_STR(m_Audio, "snp");
            return;
        }
    }
    CHECK(false);
}

static void M_End(FIXTURE *const f)
{
    if (f->active) {
        g_SceneNameEntry.end(SCENE_NONE);
    }
    HighScores_EndProcess();
    HighScores_Unload();
    Vfs_Destroy(f->data);
    Vfs_Destroy(f->files);
    Mem_Free((void *)f->assets.background.pixels);
    Mem_Free((void *)f->assets.numerals.pixels);
    Text_ShutdownRam();
    Video_Shutdown();
}

TEST(equal_score_insertion_edits_the_selected_row_and_saves_combined_commands)
{
    FIXTURE f;
    M_Init(&f);
    M_Editing(&f);
    CHECK_EQ_INT(g_HighScores->first.names[1][0], 0xbb);
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xc4);
    CHECK_EQ_INT(g_Video->pages[0][98 * VIDEO_WIDTH + 18], 14);
    CHECK_EQ_INT(g_Video->pages[1][98 * VIDEO_WIDTH + 18], 6);
    CHECK_EQ_INT(g_Palette->colors[6][0], 240);
    CHECK(!M_Step(&f, (INPUT_SAMPLE) { .shot = true }));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xaa);
    CHECK_EQ_INT(g_Video->pages[0][98 * VIDEO_WIDTH + 18], 6);
    CHECK_EQ_INT(g_Video->pages[0][98 * VIDEO_WIDTH + 19], 14);
    CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    bool complete = M_Step(
        &f, (INPUT_SAMPLE) { .shot = true, .bomb = true, .cancel = true });
    for (unsigned edge = 0; edge < 40 && !complete; edge++) {
        complete = M_Step(&f, (INPUT_SAMPLE) {});
    }
    CHECK(complete);
    CHECK_EQ_INT(f.user.writes, f.baseline_writes + 1);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Text->attributes[18][23], 0);
    g_SceneNameEntry.end(SCENE_NONE);
    f.active = false;
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_ENDING);
    CHECK(!M_LoadList(CHARACTER_REIMU, 1));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xaa);
    CHECK_EQ_INT(g_HighScores->first.names[0][1], 0xaa);
    CHECK_EQ_INT(g_HighScores->first.names[0][2], 2);
    CHECK_EQ_INT(g_HighScores->first.names[1][0], 0xbb);
    M_End(&f);
}

TEST(unranked_save_precedes_acknowledgement_and_retains_easy_clear)
{
    FIXTURE f;
    M_Init(&f);
    f.session->options.rank = 0;
    f.session->options.turbo = false;
    f.session->shot = SHOT_B;
    M_Begin(&f);
    const INPUT_SAMPLE held = { .shot = true };
    CHECK(!M_Step(&f, held));
    CHECK_EQ_INT(g_Video->pages[0][192 * VIDEO_WIDTH + 121], 2);
    CHECK_EQ_INT(g_Video->pages[0][192 * VIDEO_WIDTH + 122], 2);
    for (unsigned edge = 0; edge < 120; edge++) {
        CHECK(!M_Step(&f, held));
    }
    CHECK_EQ_INT(f.user.writes, f.baseline_writes + 1);
    CHECK_EQ_INT(g_Text->attributes[18][23], 0);
    for (unsigned edge = 0; edge < 4; edge++) {
        CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    }
    bool complete = false;
    for (unsigned edge = 0; edge < 60 && !complete; edge++) {
        complete = M_Step(&f, held);
    }
    CHECK(complete);
    CHECK_EQ_INT(f.user.writes, f.baseline_writes + 1);
    g_SceneNameEntry.end(SCENE_NONE);
    f.active = false;
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_ENDING);
    M_LoadList(CHARACTER_REIMU, 0);
    CHECK_EQ_INT(g_HighScores->first.cleared, 2);
    M_End(&f);
}

TEST(save_failure_leaves_the_file_and_is_never_retried)
{
    FIXTURE f;
    M_Init(&f);
    M_Editing(&f);
    uint8_t *const before = Mem_Dup(f.user.bytes, f.user.size);
    f.user.fail = true;
    const INPUT_SAMPLE cancel = { .cancel = true };
    bool complete;
    CHECK(Result_Ignore(M_Update(&f, &cancel, &complete)));
    CHECK(!Result_Ignore(HighScores_FlushSaves()));
    CHECK_EQ_INT(f.user.writes, f.baseline_writes + 1);
    CHECK_EQ_INT(memcmp(before, f.user.bytes, f.user.size), 0);
    CHECK(Result_Ignore(HighScores_FlushSaves()));
    CHECK_EQ_INT(f.user.writes, f.baseline_writes + 1);
    Mem_Free(before);
    M_End(&f);
}

TEST(held_navigation_retains_the_repeat_byte_through_its_wrap)
{
    FIXTURE f;
    M_Init(&f);
    M_Editing(&f);
    const INPUT_SAMPLE right = { .right = true };
    CHECK(!M_Step(&f, right));
    for (unsigned edge = 0; edge < 32; edge++) {
        CHECK(!M_Step(&f, right));
    }
    CHECK_EQ_INT(g_Text->attributes[18][25], TEXT_GREEN | TEXT_REVERSE);
    CHECK(!M_Step(&f, right));
    CHECK_EQ_INT(g_Text->attributes[18][27], TEXT_GREEN | TEXT_REVERSE);
    for (unsigned edge = 0; edge < 333; edge++) {
        CHECK(!M_Step(&f, right));
    }
    CHECK_EQ_INT(g_Text->attributes[18][45], TEXT_GREEN | TEXT_REVERSE);
    for (unsigned edge = 0; edge < 34; edge++) {
        CHECK(!M_Step(&f, right));
        CHECK_EQ_INT(g_Text->attributes[18][45], TEXT_GREEN | TEXT_REVERSE);
    }
    CHECK(!M_Step(&f, right));
    CHECK_EQ_INT(g_Text->attributes[18][47], TEXT_GREEN | TEXT_REVERSE);
    CHECK_EQ_INT(f.user.writes, f.baseline_writes);
    M_End(&f);
}

TEST(eight_letters_select_enter_and_confirmation_saves_without_bomb_deletion)
{
    FIXTURE f;
    M_Init(&f);
    M_Editing(&f);
    for (unsigned index = 0; index < 8; index++) {
        CHECK(!M_Step(&f, (INPUT_SAMPLE) { .shot = true }));
        CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
        CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    }
    CHECK_EQ_INT(g_Text->attributes[20][55], TEXT_GREEN | TEXT_REVERSE);
    bool complete = M_Step(
        &f, (INPUT_SAMPLE) { .shot = true, .bomb = true, .cancel = true });
    for (unsigned edge = 0; edge < 40 && !complete; edge++) {
        complete = M_Step(&f, (INPUT_SAMPLE) {});
    }
    CHECK(complete);
    g_SceneNameEntry.end(SCENE_NONE);
    f.active = false;
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_ENDING);
    M_LoadList(CHARACTER_REIMU, 1);
    for (unsigned index = 0; index < 8; index++) {
        CHECK_EQ_INT(g_HighScores->first.names[0][index], 0xaa);
    }
    CHECK_EQ_INT(g_HighScores->first.names[0][8], 0);
    CHECK_EQ_INT(f.user.writes, f.baseline_writes + 1);
    M_End(&f);
}

TEST(signed_owned_numerals_and_unowned_draws_preserve_the_score_bytes)
{
    FIXTURE f;
    M_Init(&f);
    f.session->score[7] = 160;
    f.session->score[6] = 200;
    M_Editing(&f);
    CHECK_EQ_INT(g_Video->pages[0][96 * VIDEO_WIDTH + 156], 3);
    CHECK_EQ_INT(g_Video->pages[0][96 * VIDEO_WIDTH + 172], 6);
    CHECK_EQ_INT(g_HighScores->first.scores[0][7], 0x40);
    CHECK_EQ_INT(g_HighScores->first.scores[0][6], 0x68);
    bool complete = M_Step(&f, (INPUT_SAMPLE) { .cancel = true });
    for (unsigned edge = 0; edge < 40 && !complete; edge++) {
        complete = M_Step(&f, (INPUT_SAMPLE) {});
    }
    CHECK(complete);
    g_SceneNameEntry.end(SCENE_NONE);
    f.active = false;
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_ENDING);
    M_LoadList(CHARACTER_REIMU, 1);
    CHECK_EQ_INT(g_HighScores->first.scores[0][7], 0x40);
    CHECK_EQ_INT(g_HighScores->first.scores[0][6], 0x68);
    M_End(&f);
}

static uint8_t m_Picture[64];
static size_t m_PictureBits;
static uint8_t m_Numerals[32 + 48 + 20 * 128];
static unsigned m_LoadVariant;

static void M_Bit(const bool value)
{
    if (value) {
        m_Picture[m_PictureBits / 8] |= 0x80 >> (m_PictureBits % 8);
    }
    m_PictureBits++;
}

static void M_LoadFiles(void)
{
    memset(m_Picture, 0, sizeof(m_Picture));
    const uint16_t width = m_LoadVariant == 3 ? 8 : VIDEO_WIDTH;
    const uint8_t header[] = {
        'P',
        'i',
        0x1a,
        0,
        0x80,
        1,
        2,
        4,
        'P',
        'C',
        '9',
        '8',
        0,
        0,
        width >> 8,
        width,
        VIDEO_HEIGHT >> 8,
        VIDEO_HEIGHT & 255,
    };
    memcpy(m_Picture, header, sizeof(header));
    m_PictureBits = sizeof(header) * 8;
    const char *bits = "01111100100";
    for (; *bits != 0; bits++) {
        M_Bit(*bits == '1');
    }
    const uint32_t pairs = (uint32_t)width * VIDEO_HEIGHT / 2;
    unsigned exponent = 0;
    for (uint32_t remaining = pairs; remaining > 1; remaining >>= 1) {
        M_Bit(true);
        exponent++;
    }
    M_Bit(false);
    while (exponent != 0) {
        exponent--;
        M_Bit((pairs & (1u << exponent)) != 0);
    }
    memset(m_Numerals, 0, sizeof(m_Numerals));
    memcpy(m_Numerals, "BFNT\x1a", 5);
    m_Numerals[5] = 0x83;
    m_Numerals[8] = m_Numerals[10] = 16;
    m_Numerals[14] = m_LoadVariant == 2 ? 18 : 19;
    memset(m_Numerals + 80, 0x33, sizeof(m_Numerals) - 80);
}

static bool M_ContainsAsset(const VFS_SOURCE *source, const char *const path)
{
    return Str_EqualIgnoreCase(path, "op/HI01.PI")
        || (m_LoadVariant != 1 && Str_EqualIgnoreCase(path, "op/SCNUM2.BFT"));
}

static RESULT M_OpenAsset(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    if (Str_EqualIgnoreCase(path, "op/HI01.PI")) {
        Reader_OpenBuffer(out, m_Picture, (m_PictureBits + 7) / 8, path);
    } else {
        Reader_OpenBuffer(out, m_Numerals, sizeof(m_Numerals), path);
    }
    return OK;
}

static void M_CloseAsset(VFS_SOURCE *source)
{
}

static const VFS_SOURCE_FUNCS m_AssetFunctions = {
    .contains = M_ContainsAsset,
    .open = M_OpenAsset,
    .close = M_CloseAsset,
};

TEST(loader_is_quiet_and_releases_all_partial_allocations)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "authored name_entry font", rom, 288768);
    Mem_Free(rom);
    TEXT_FONT font;
    CHECK(Result_Ignore(Fonts_Load(&font)));
    VFS_SOURCE source = {
        .name = "authored name_entry assets",
        .funcs = &m_AssetFunctions,
    };
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &source, 0);
    Palette_Init(Video_SetDac);
    Palette_SetToneQuiet(37);
    const PALETTE_STATE palette = *g_Palette;
    Random_Seed(777);
    const RANDOM_STATE random = *g_Random;
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    for (m_LoadVariant = 0; m_LoadVariant < 4; m_LoadVariant++) {
        M_LoadFiles();
        NAME_ENTRY_ASSETS assets;
        const RESULT result =
            NameEntryAssets_Load(files, &font, &memory.allocator, &assets);
        if (m_LoadVariant == 0) {
            CHECK(Result_Log(result, LOG_LEVEL_ERROR));
            CHECK_EQ_INT(assets.background.width, VIDEO_WIDTH);
            CHECK_EQ_INT(assets.numerals.count, 20);
            CHECK(assets.slow_notice.count > 20);
        } else {
            CHECK(!Result_Ignore(result));
            const NAME_ENTRY_ASSETS empty = {};
            CHECK_EQ_INT(memcmp(&assets, &empty, sizeof(assets)), 0);
        }
        NameEntryAssets_Free(&assets, &memory.allocator);
        NameEntryAssets_Free(&assets, &memory.allocator);
        CHECK_EQ_INT(memory.live_blocks, 0);
        CHECK_EQ_INT(memory.size_errors, 0);
        CHECK_EQ_INT(memcmp(g_Palette, &palette, sizeof(palette)), 0);
        CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
    }
    Vfs_Destroy(files);
    Fonts_Free(&font);
    FontRegistry_Reset(false);
}

TEST(scene_opens_the_next_screen_by_the_ending)
{
    static const END_SEQUENCE sequences[] = {
        END_SEQUENCE_EXTRA,
        END_SEQUENCE_SCORE,
        END_SEQUENCE_GOOD,
    };
    static const SCENE_EVENT events[] = {
        SCENE_EVENT_OPEN_CONGRATULATIONS,
        SCENE_EVENT_OPEN_VERDICT,
        SCENE_EVENT_RETURN_OPENING,
    };
    for (unsigned variant = 0; variant < 3; variant++) {
        FIXTURE f;
        M_Init(&f);
        f.session->options.rank = 0;
        f.session->options.turbo = false;
        f.session->shot = SHOT_B;
        M_Begin(&f);
        Input_Clear();
        fake_Scene = (FAKE_SCENE) {};
        m_Fade = 0;
        INPUT_SAMPLE sample = { .shot = true };
        Input_Store(&sample);
        CHECK(Result_Ignore(g_SceneNameEntry.begin(SCENE_NAME_ENTRY)));
        for (unsigned edge = 0; edge < 124; edge++) {
            Wait_VSync();
            sample = (INPUT_SAMPLE) { .shot = edge < 120 };
            Input_Store(&sample);
            g_SceneNameEntry.update();
        }
        CHECK_EQ_INT(fake_Scene.notifies, 0);
        TestSession_Edit()->end_sequence = sequences[variant];
        Palette_SetTone(100);
        sample = (INPUT_SAMPLE) { .shot = true };
        Input_Store(&sample);
        for (unsigned edge = 0; edge < 60 && fake_Scene.notifies == 0; edge++) {
            Wait_VSync();
            g_SceneNameEntry.update();
        }
        CHECK_EQ_INT(fake_Scene.notifies, 1);
        CHECK_EQ_INT(fake_Scene.event, events[variant]);
        CHECK_EQ_INT(m_Fade, variant == 2 ? 4 : 0);
        if (variant == 0) {
            CHECK_EQ_INT(g_Palette->tone, 0);
        }
        M_End(&f);
    }
}
