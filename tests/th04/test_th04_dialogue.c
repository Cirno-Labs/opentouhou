#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_session.h"
#include "tests/th04/th04_wait.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/input.h"
#include "th04/scenes/dialogue.h"
#include "th04/wait.h"

#include "core/base/arena.h"
#include "core/base/cp932.h"
#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static uint8_t m_Bytes[65536];
static const char *m_OverrideName;
static const char *m_OverrideText;
static const char *m_SecondName;
static const char *m_SecondText;
static const char *m_Missing;
static bool m_BadPortrait;
static TEXT_FONT m_Font;
static VFS *m_Files;
static ARENA m_Memory;
static DIALOGUE_ASSETS m_Assets;
static BFNT_PATTERN_IMAGE m_Patterns[256];
static uint16_t m_PatternCount;
static unsigned m_Clears;
static unsigned m_Appends;
static AUDIO m_Audio;

bool Audio_IsMusicOn(void)
{
    return m_Audio.music != MUSIC_OFF;
}

bool Audio_AreEffectsOn(void)
{
    return m_Audio.effects != EFFECTS_OFF;
}

static int16_t m_Effects[16];
static size_t m_EffectCount;
static unsigned m_Resets;
static unsigned m_Updates;
static unsigned m_MusicLoads;
static unsigned m_MusicStarts;
static unsigned m_MusicStops;

static unsigned m_DialogueResumes;

void Gameplay_ResumeDialogue(void)
{
    m_DialogueResumes++;
}

void Gameplay_ClearStagePatterns(void)
{
    memset(m_Patterns + 128, 0, sizeof(m_Patterns) / 2);
    m_PatternCount = 128;
    m_Clears++;
}

RESULT Gameplay_AppendPatterns(const BFNT_PATTERN_BANK *const bank)
{
    FAIL_IF(bank->count > 256 - m_PatternCount, "Authored pattern capacity");
    for (uint16_t image = 0; image < bank->count; image++) {
        m_Patterns[m_PatternCount++] = (BFNT_PATTERN_IMAGE) { bank, image };
    }
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
    m_Appends++;
    return OK;
}

const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    return m_Patterns;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    CHECK_EQ_STR(name, "ST00B");
    *out = MUSIC_ST00B;
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_ST00B);
    m_MusicLoads++;
}

void Audio_StartSong(void)
{
    m_MusicStarts++;
}

void Audio_StopSong(void)
{
    m_MusicStops++;
}

void Audio_ResetEffects(void)
{
    m_Resets++;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(m_EffectCount < ARRAY_SIZE(m_Effects));
    m_Effects[m_EffectCount++] = id;
}

void Audio_UpdateEffects(void)
{
    m_Updates++;
}

static void M_Word(const size_t offset, const uint16_t value)
{
    m_Bytes[offset] = (uint8_t)value;
    m_Bytes[offset + 1] = (uint8_t)(value >> 8);
}

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return Str_StartsWith(path, "main/")
        && (m_Missing == nullptr || !Str_EqualIgnoreCase(path + 5, m_Missing));
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    const char *const name = path + 5;
    size_t size;
    if (Str_EndsWith(name, ".txt")) {
        const char *const text = m_OverrideName != nullptr
                && Str_EqualIgnoreCase(name, m_OverrideName)
            ? m_OverrideText
            : m_SecondName != nullptr
                && Str_EqualIgnoreCase(name, m_SecondName) //
            ? m_SecondText
            : "\\#\\#\\#";
        char *encoded;
        MUST(Cp932_Encode(text, strlen(text), &encoded));
        size = strlen(encoded);
        CHECK(size < sizeof(m_Bytes));
        memcpy(m_Bytes, encoded, size);
        Mem_Free(encoded);
    } else if (
        Str_EndsWith(name, ".bft")
        || Str_EqualIgnoreCase(name, "ｱｲｳｴｵｶｷｸｹｺｻｼ")) {
        memcpy(m_Bytes, "BFNT\x1a", 5);
        m_Bytes[5] = 0x83;
        M_Word(8, 16);
        M_Word(10, 16);
        memset(m_Bytes + 32, 51, 48);
        memset(m_Bytes + 80, 0x55, 128);
        size = 208;
    } else {
        CHECK(Str_EndsWith(name, ".cd2"));
        uint8_t bank = 0;
        uint8_t count = 4;
        if (Str_StartsWith(name, "kao")) {
            bank = (uint8_t)(name[3] - '0');
            count = bank == 0 ? 6 : bank == 1 ? 5 : bank == 2 ? 3 : 4;
        } else {
            bank = (uint8_t)(name[3] - '0' + 4);
            count = name[3] == '5' //
                ? 2
                : name[3] == '6' || name[3] == '8' //
                    ? 1
                    : name[3] == '7' //
                        ? 3
                        : 4;
        }
        M_Word(0, 2048);
        M_Word(2, 128);
        M_Word(
            4,
            m_BadPortrait && Str_EqualIgnoreCase(name, "BSS8.CD2") ? 127 : 128);
        M_Word(8, 4);
        m_Bytes[10] = count;
        m_Bytes[11] = 1;
        for (uint8_t image = 0; image < count; image++) {
            const uint8_t color = (bank + image + 1) & 15;
            const size_t start = 16 + (size_t)image * 2048 * 5;
            memset(m_Bytes + start, 255, 2048);
            for (uint8_t plane = 0; plane < 4; plane++) {
                memset(
                    m_Bytes + start + (plane + 1) * 2048,
                    (color & (1 << plane)) != 0 ? 255 : 0, 2048);
            }
        }
        size = 16 + (size_t)count * 2048 * 5;
    }
    Reader_OpenBuffer(out, m_Bytes, size, path);
    return OK;
}

static void M_Close(VFS_SOURCE *source)
{
}

static const VFS_SOURCE_FUNCS m_Functions = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static VFS_SOURCE m_Source = {
    .name = "authored dialogue assets",
    .funcs = &m_Functions,
};

static void M_Init(void)
{
    m_OverrideName = m_OverrideText = m_SecondName = m_SecondText = nullptr;
    m_Missing = nullptr;
    m_BadPortrait = false;
    Input_Clear();
    memset(m_Patterns, 0, sizeof(m_Patterns));
    memset(&m_Audio, 0, sizeof(m_Audio));
    m_PatternCount = 128;
    m_Clears = m_Appends = 0;
    m_EffectCount = 0;
    m_Resets = m_Updates = 0;
    m_MusicLoads = m_MusicStarts = m_MusicStops = 0;
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "authored dialogue font", rom, 288768);
    Mem_Free(rom);
    CHECK(Result_Ignore(FontAssets_Load(&m_Font)));
    m_Files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(m_Files, "", &m_Source, 0);
    Arena_Create(&m_Memory, "TH04 test", 64 * 1024 * 1024);
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Text_SetFont(&m_Font);
    Text_SetGaiji(nullptr);
    Wait_BeginApplication();
    Wait_BeginProgram();
    Palette_Bind(Video_SetDac);
}

static void M_Free(void)
{
    Dialogue_End();
    memset(m_Patterns, 0, sizeof(m_Patterns));
    Text_ShutdownRam();
    Video_Shutdown();
    FontAssets_Free(&m_Font);
    Arena_Free(&m_Memory);
    Vfs_Destroy(m_Files);
    FontRegistry_Reset(false);
}

static void M_Load(void)
{
    CHECK(Result_Log(
        DialogueAssets_Load(
            m_Files, &m_Font, Arena_Allocator(&m_Memory), &m_Assets),
        LOG_LEVEL_ERROR));
    fake_Assets.dialogue = m_Assets;
    Dialogue_Begin(&fake_Assets.dialogue);
}

// Whether the last update failed: it shut the program down.
static bool M_Failed(void)
{
    return fake_Scene.notifies > 0 && fake_Scene.event == SCENE_EVENT_SHUTDOWN;
}

// Whether the last update completed: it closed and resumed gameplay.
static bool M_Done(void)
{
    return fake_Scene.notifies > 0 && fake_Scene.event == SCENE_EVENT_DONE;
}

// Begins the scene on script, which runs its first update with sample, and
// returns whether it completed.
static bool M_Start(
    const DIALOGUE_SCRIPT *const script, const INPUT_SAMPLE *const sample)
{
    static SCENE_EVENT_DIALOGUE_ARGS args;
    args.bad_ending = script == m_Assets.bad[script->character];
    TestSession_Edit()->character = script->character;
    TestSession_Edit()->stage = script->stage;
    fake_Scene = (FAKE_SCENE) {
        .top = SCENE_DIALOGUE,
        .stack.payload = &args,
    };
    Input_Store(sample);
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_GAMEPLAY)));
    CHECK(!M_Failed());
    return M_Done();
}

static void M_Update(const INPUT_SAMPLE *const sample)
{
    fake_Scene.notifies = 0;
    Input_Store(sample);
    g_SceneDialogue.update();
}

static bool M_Step(const INPUT_SAMPLE *const sample, const bool edge)
{
    if (edge) {
        Wait_VSync();
    }
    M_Update(sample);
    CHECK(!M_Failed());
    return M_Done();
}

static void M_Finish(void)
{
    const INPUT_SAMPLE released = {};
    for (size_t edge = 0; edge < 2000; edge++) {
        if (M_Step(&released, true)) {
            return;
        }
    }
    CHECK(false);
}

TEST(dialogue_preloads_quietly_and_reports_failures)
{
    M_Init();
    Palette_SetToneQuiet(37);
    const PALETTE_STATE palette = *g_Palette;
    Random_Seed(777);
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    const RANDOM_STATE random = *g_Random;
    for (size_t variant = 0; variant < 5; variant++) {
        m_Missing = variant == 1 //
            ? "_DM16.TXT"
            : variant == 2 //
                ? "AUTH.BFT"
                : nullptr;
        m_BadPortrait = variant == 3;
        m_OverrideName = variant == 2 //
            ? "_DM00.TXT"
            : variant == 4 //
                ? "_DM14B.TXT"
                : nullptr;
        m_OverrideText = variant == 2 ? "\\l,AUTH.BFT \\#\\#" : "0あ";
        const RESULT result = DialogueAssets_Load(
            m_Files, &m_Font, Arena_Allocator(&m_Memory), &m_Assets);
        if (variant == 0) {
            CHECK(Result_Log(result, LOG_LEVEL_ERROR));
            for (size_t character = 0; character < CHARACTER_COUNT;
                 character++) {
                for (size_t stage = 0; stage < 7; stage++) {
                    CHECK(m_Assets.stage[character][stage] != nullptr);
                }
                CHECK(m_Assets.bad[character] != nullptr);
            }
        } else {
            CHECK(!Result_Ignore(result));
        }
        CHECK_EQ_INT(memcmp(&palette, g_Palette, sizeof(palette)), 0);
        CHECK_EQ_INT(memcmp(&random, g_Random, sizeof(random)), 0);
        CHECK_EQ_INT(m_EffectCount, 0);
    }
    M_Free();
}

TEST(dialogue_text_skip_still_requires_paired_release_and_press)
{
    for (uint8_t front = 0; front < 2; front++) {
        M_Init();
        m_OverrideName = "_DM00.TXT";
        m_OverrideText = "0\\=0あ\\$\\#1\\=1い\\$\\#";
        M_Load();
        for (uint8_t page = 0; page < 2; page++) {
            Video_AccessPage(page);
            for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                Video_WritePixel(i, 0, i < VIDEO_VISIBLE_SIZE ? page + 2 : 5);
            }
        }
        Video_ShowPage(front);
        const INPUT_SAMPLE held = { .shot = true };
        const INPUT_SAMPLE released = {};
        for (size_t scene = 0; scene < 2; scene++) {
            CHECK(!M_Start(m_Assets.stage[0][0], &held));
            for (size_t i = 0; i < 37; i++) {
                CHECK(!M_Step(&held, true));
            }
            CHECK_EQ_INT(
                g_Text->codes[scene == 0 ? 20 : 12][scene == 0 ? 20 : 6],
                scene == 0 ? 0x2204 : 0x2404);
            CHECK_EQ_INT(
                g_Video->pages[front]
                              [(scene == 0 ? 240 : 112) * 640
                               + (scene == 0 ? 32 : 288)],
                scene == 0 ? 1 : 6);
            CHECK(!M_Step(&released, true));
            CHECK(!M_Step(&released, true));
            CHECK(!M_Step(&held, true));
            CHECK(M_Step(&released, true));
            CHECK(M_Step(&released, false));
            CHECK_EQ_INT(g_Video->drawing_page, front ^ 1);
            CHECK_EQ_INT(g_Video->visible_page, front);
        }
        CHECK_EQ_INT(g_Video->pages[0][0], 2);
        CHECK_EQ_INT(g_Video->pages[1][0], 3);
        CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE], 5);
        CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE], 5);
        M_Free();
    }
}

TEST(dialogue_replacement_discards_only_the_script_cursor)
{
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "0\\t37\\e\\#\\#\\#";
    m_SecondName = "_DM01.TXT";
    m_SecondText = "\\e\\ga9\\k2\\#\\#";
    M_Load();
    M_Start(m_Assets.stage[0][0], &(INPUT_SAMPLE) {});
    M_Finish();
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(m_Effects[0], 100);
    CHECK_EQ_INT(g_Palette->tone, 37);
    const INPUT_SAMPLE released = {};
    CHECK(!M_Start(m_Assets.stage[0][1], &released));
    for (size_t i = 0; i < 36; i++) {
        CHECK(!M_Step(&released, true));
    }
    CHECK_EQ_INT(m_EffectCount, 2);
    CHECK_EQ_INT(m_Effects[1], 100);
    CHECK_EQ_INT(g_Text->codes[20][20], 0x0956);
    M_Finish();
    M_Start(m_Assets.stage[0][0], &(INPUT_SAMPLE) {});
    M_Finish();
    CHECK_EQ_INT(m_EffectCount, 3);
    CHECK_EQ_INT(m_Effects[2], 100);
    CHECK_EQ_INT(m_Resets, 3);
    CHECK_EQ_INT(m_Updates, 3);
    M_Free();
}

TEST(dialogue_extra_portraits_follow_the_three_real_exits)
{
    M_Init();
    m_OverrideName = "_DM06.TXT";
    m_OverrideText = "1\\=0\\k2\\#\\#1\\=2\\k2\\#\\#1\\=0\\k2\\#\\#";
    M_Load();
    const INPUT_SAMPLE released = {};
    const uint8_t colors[] = { 11, 14, 13 };
    for (size_t scene = 0; scene < 3; scene++) {
        CHECK(!M_Start(m_Assets.stage[0][STAGE_EXTRA], &released));
        for (size_t i = 0; i < 37; i++) {
            CHECK(!M_Step(&released, true));
        }
        CHECK_EQ_INT(g_Video->pages[0][112 * 640 + 288], colors[scene]);
        M_Finish();
    }
    M_Free();
}

TEST(dialogue_portrait_alias_uses_the_absolute_slot_and_current_side)
{
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "0\\=6\\k2\\#\\#\\#";
    M_Load();
    const INPUT_SAMPLE released = {};
    CHECK(!M_Start(m_Assets.stage[0][0], &released));
    for (size_t edge = 0; edge < 37; edge++) {
        CHECK(!M_Step(&released, true));
    }
    CHECK_EQ_INT(g_Video->pages[0][240 * 640 + 32], 5);
    M_Finish();
    M_Free();
}

TEST(dialogue_bad_script_replacement_retains_freed_boss_bindings)
{
    M_Init();
    m_OverrideName = "_DM04.TXT";
    m_OverrideText = "1\\d\\#\\#\\#";
    m_SecondName = "_DM04B.TXT";
    m_SecondText = "\\=0\\#";
    M_Load();
    M_Start(m_Assets.stage[0][STAGE_FIVE], &(INPUT_SAMPLE) {});
    M_Finish();
    const INPUT_SAMPLE released = {};
    CHECK(!M_Start(m_Assets.bad[0], &released));
    for (size_t edge = 0; edge < 36; edge++) {
        CHECK(!M_Step(&released, true));
    }
    Wait_VSync();
    M_Update(&released);
    CHECK(M_Failed());
    M_Free();
}

TEST(dialogue_fade_completion_does_not_reuse_an_old_counter_wait)
{
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "\\fi1\\ga1\\k2\\#\\#";
    M_Load();
    const INPUT_SAMPLE released = {};
    CHECK(!M_Start(m_Assets.stage[0][0], &released));
    for (size_t edge = 0; edge < 36; edge++) {
        CHECK(!M_Step(&released, true));
    }
    TestWait_SetCount1(65520);
    for (size_t edge = 0; edge < 18; edge++) {
        CHECK(!M_Step(&released, true));
    }
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Text->codes[0][0], 0x0156);
    M_Finish();
    M_Free();
}

TEST(dialogue_resource_name_can_use_twelve_single_byte_katakana)
{
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "\\c\\l,ｱｲｳｴｵｶｷｸｹｺｻｼ \\#\\#\\#";
    M_Load();
    M_Start(m_Assets.stage[0][0], &(INPUT_SAMPLE) {});
    M_Finish();
    CHECK_EQ_INT(m_Appends, 1);
    CHECK(m_Patterns[128].bank != nullptr);
    CHECK_EQ_INT(g_Palette->colors[0][0], 51);
    CHECK_EQ_INT(g_Video->palette[0].red, 0);
    M_Free();
}

TEST(dialogue_force_effect_narrows_after_reset_and_keeps_rejected_reset)
{
    M_Init();
    m_Audio.effects = EFFECTS_FM;
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "\\e256\\e257\\e272\\e255\\e511\\e767\\e999\\#\\#";
    M_Load();
    const INPUT_SAMPLE released = {};
    CHECK(!M_Start(m_Assets.stage[0][0], &released));
    for (size_t edge = 0; edge < 35; edge++) {
        CHECK(!M_Step(&released, true));
    }
    Wait_VSync();
    M_Update(&released);
    CHECK(M_Failed());
    CHECK_EQ_INT(m_Resets, 7);
    CHECK_EQ_INT(m_EffectCount, 3);
    CHECK_EQ_INT(m_Effects[0], 0);
    CHECK_EQ_INT(m_Effects[1], 1);
    CHECK_EQ_INT(m_Effects[2], 16);
    CHECK_EQ_INT(m_Updates, 6);
    M_Free();
}

TEST(dialogue_commands_keep_raw_palette_roll_and_service_order)
{
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText =
        "\\c\\l,絵.BFT \\b40,399,128\\T33\\fi0\\wo0\\g0\\e1"
        "\\m,ST00B \\m$\\m*\\Z\\#\\#\\#";
    M_Load();
    M_Start(m_Assets.stage[0][0], &(INPUT_SAMPLE) {});
    M_Finish();
    CHECK_EQ_INT(m_Clears, 1);
    CHECK_EQ_INT(m_Appends, 1);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 40], 5);
    CHECK_EQ_INT(g_Video->pages[0][40], 5);
    CHECK_EQ_INT(g_Video->pages[0][14 * 640 + 40], 5);
    CHECK_EQ_INT(g_Video->pages[0][15 * 640 + 40], 0);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE], 0);
    CHECK_EQ_INT(g_Palette->colors[0][0], 51);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->scroll, 0);
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(m_Effects[0], 1);
    CHECK_EQ_INT(m_MusicLoads, 1);
    CHECK_EQ_INT(m_MusicStarts, 2);
    CHECK_EQ_INT(m_MusicStops, 1);
    M_Free();
}

// Runs the dialogue scene from begin to its close, as the top scene top.
static void M_RunScene(const bool bad_ending)
{
    const INPUT_SAMPLE released = {};
    Input_Store(&released);
    static SCENE_EVENT_DIALOGUE_ARGS args;
    args.bad_ending = bad_ending;
    fake_Scene = (FAKE_SCENE) {
        .top = SCENE_DIALOGUE,
        .stack.payload = &args,
    };
    const unsigned resumes = m_DialogueResumes;
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_GAMEPLAY)));
    for (size_t edge = 0; edge < 2000 && fake_Scene.notifies == 0; edge++) {
        Wait_VSync();
        g_SceneDialogue.update();
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    CHECK_EQ_INT(m_DialogueResumes, resumes + 1);
}

TEST(dialogue_scene_starts_the_stage_or_bad_script_and_resumes_main)
{
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "0\\t37\\e\\#\\#\\#";
    m_SecondName = "_DM01.TXT";
    m_SecondText = "\\e\\ga9\\k2\\#\\#";
    M_Load();
    Input_Clear();
    fake_Assets.dialogue = m_Assets;
    fake_Assets.dialogue.bad[CHARACTER_REIMU] = m_Assets.stage[0][1];
    TestSession_Edit()->character = CHARACTER_REIMU;
    TestSession_Edit()->stage = STAGE_ONE;
    Palette_SetTone(100);
    M_RunScene(true);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_RunScene(false);
    CHECK_EQ_INT(g_Palette->tone, 37);
    M_Free();
}

TEST(text_moves_one_column_past_halfwidth_glyphs_and_two_past_others)
{
    static const TEXT_GLYPH a = { .selector = 'a', .advance = 8 };
    static const TEXT_GLYPH kanji = { .selector = 0x2422, .advance = 16 };
    static const TEXT_GLYPH unit[2] = {
        { .selector = 'c', .advance = 8 },
        { .selector = 'd', .advance = 8 },
    };
    static const TEXT_GLYPH b = { .selector = 'b', .advance = 8 };
    M_Init();
    m_OverrideName = "_DM00.TXT";
    m_OverrideText = "0\\#\\#\\#";
    M_Load();
    DIALOGUE_SCRIPT *const script = (DIALOGUE_SCRIPT *)m_Assets.stage[0][0];
    const FONTS_TEXT texts[] = {
        { &a, 1 },
        { &kanji, 1 },
        { unit, 2 },
        { &b, 1 },
    };
    DIALOGUE_COMMAND edited[ARRAY_SIZE(texts) + 3] = {
        { .kind = DIALOGUE_BOX },
    };
    edited[ARRAY_SIZE(texts) + 1].kind = DIALOGUE_KEY;
    edited[ARRAY_SIZE(texts) + 2].kind = DIALOGUE_STOP;
    for (size_t i = 0; i < ARRAY_SIZE(texts); i++) {
        edited[i + 1] = (DIALOGUE_COMMAND) {
            .kind = DIALOGUE_TEXT,
            .text = texts[i],
        };
    }
    DIALOGUE_COMMAND *const original = script->commands;
    const int32_t count = script->count;
    script->commands = edited;
    script->count = (int32_t)ARRAY_SIZE(edited);
    const INPUT_SAMPLE held = { .shot = true };
    M_Start(script, &held);
    for (size_t i = 0; i < 60; i++) {
        CHECK(!M_Step(&held, true));
    }
    CHECK_EQ_INT(g_Text->codes[20][20], 'a');
    CHECK_EQ_INT(g_Text->codes[20][23], 'c');
    CHECK_EQ_INT(g_Text->codes[20][24], 'd');
    CHECK_EQ_INT(g_Text->codes[20][25], 'b');
    script->commands = original;
    script->count = count;
    M_Free();
}
