#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/cutscene.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/assets/loaders/verdict.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/verdict.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/arena.h"
#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <stdio.h>

static VFS *m_Files;
static TEXT_FONT m_Font;
static ARENA m_Memory;
static SESSION *m_Session;
static TEXT_GLYPH m_Gaiji[256];
static AUDIO m_Audio;
static const char *m_Script;
static const char *m_Missing;
static int32_t m_PictureWidth;
static int32_t m_PictureHeight;
static uint16_t m_Measure;
static unsigned m_Opens;
static unsigned m_Songs;
static unsigned m_EffectResets;
static unsigned m_EffectUpdates;
static int16_t m_Effect;
static int8_t m_Fade;

static bool m_ShortCommentary;
// Names the one overlay that the files have, with its text, or nullptr.
static const char *m_OverlayPath;
static const char *m_Overlay;

bool Audio_IsMusicOn(void)
{
    return m_Audio.music != MUSIC_OFF;
}

bool Audio_AreEffectsOn(void)
{
    return m_Audio.effects != EFFECTS_OFF;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    FAIL_IF(!Str_EqualIgnoreCase(name, "staff"), "Unexpected song %s", name);
    *out = MUSIC_STAFF;
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_STAFF);
    m_Songs++;
}

void Audio_StopSong(void)
{
}

void Audio_StartSong(void)
{
}

void Audio_FadeSong(const int8_t speed)
{
    m_Fade = speed;
}

uint16_t Audio_GetSongMeasure(void)
{
    CHECK(m_Audio.music != MUSIC_OFF);
    return m_Measure;
}

void Audio_ResetEffects(void)
{
    m_EffectResets++;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    m_Effect = id;
}

void Audio_UpdateEffects(void)
{
    m_EffectUpdates++;
}

static uint8_t M_Pixel(const size_t index)
{
    return (uint8_t)((index / 640 + index % 640 / 320) % 15 + 1);
}

RESULT Pi_LoadFile(
    VFS *files, const char *const path, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    m_Opens++;
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        m_Missing != nullptr && Str_EqualIgnoreCase(path, m_Missing),
        "Authored missing picture");
    out->width = Str_EqualIgnoreCase(path, "op/P.PI") ? m_PictureWidth : 640;
    out->height = Str_EqualIgnoreCase(path, "op/P.PI") ? m_PictureHeight : 400;
    const size_t size = (size_t)out->width * out->height;
    out->pixels = Allocator_Alloc(allocator, size);
    uint8_t color = 0;
    if (Str_StartsWith(path, "op/CONG")) {
        color = (uint8_t)(path[7] - '0' + (path[8] - '0') * 2 + 1);
    }
    for (size_t i = 0; i < size; i++) {
        out->pixels[i] = color != 0 ? color : M_Pixel(i);
    }
    for (size_t i = 0; i < 16; i++) {
        out->palette[i] = (GFX_COLOR) { 0x70, 0x50, 0x30, 255 };
    }
    return OK;
}

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    if (Str_EndsWith(path, ".lines")) {
        return m_OverlayPath != nullptr
            && Str_EqualIgnoreCase(path, m_OverlayPath);
    }
    return Str_StartsWith(path, "op/");
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    m_Opens++;
    FAIL_IF(
        m_Missing != nullptr && Str_EqualIgnoreCase(path, m_Missing),
        "Authored missing resource");
    if (Str_EndsWith(path, ".lines")) {
        Reader_OpenBuffer(out, m_Overlay, strlen(m_Overlay), path);
    } else if (Str_EqualIgnoreCase(path, "op/_UDE.TXT")) {
        const size_t size = m_ShortCommentary ? 779 : 780;
        uint8_t *const bytes = Mem_Alloc(size);
        memset(bytes, 'A', size);
        Reader_OpenOwnedBuffer(out, bytes, size, &g_HeapAllocator, path);
    } else if (Str_EndsWith(path, ".txt")) {
        Reader_OpenBuffer(out, m_Script, strlen(m_Script), path);
    } else {
        CHECK(Str_EndsWith(path, ".cdg"));
        const bool second = Str_EndsWith(path, "b.cdg");
        const uint16_t height = second ? 31 : 32;
        const uint16_t plane_size = height * 4;
        const size_t size = 16 + plane_size * (second ? 4 : 5);
        uint8_t *const bytes = Mem_AllocZ(size);
        bytes[0] = (uint8_t)plane_size;
        bytes[2] = 32;
        bytes[4] = (uint8_t)height;
        bytes[8] = 1;
        bytes[10] = 1;
        bytes[11] = second ? CDG_COLORS : CDG_ALPHA_COLORS;
        memset(bytes + 16, 0x81, size - 16);
        Reader_OpenOwnedBuffer(out, bytes, size, &g_HeapAllocator, path);
    }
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

static VFS_SOURCE m_Source = { .funcs = &m_Functions };

static void M_Init(void)
{
    m_Script = "\\$";
    m_Missing = nullptr;
    m_PictureWidth = 640;
    m_PictureHeight = 400;
    m_Opens = m_Songs = m_EffectResets = m_EffectUpdates = 0;
    m_Effect = -1;
    m_Fade = 0;
    m_Measure = 0;
    m_ShortCommentary = false;
    m_OverlayPath = nullptr;
    m_Overlay = nullptr;
    Input_Clear();
    memset(&m_Audio, 0, sizeof(m_Audio));
    memset(m_Gaiji, 0, sizeof(m_Gaiji));
    m_Gaiji[128].rows[0] = 0x8000;
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    for (uint8_t code = 'A'; code <= 'D'; code++) {
        rom[0x800 + code * 16] = 0x80;
    }
    FontRegistry_AddFile("FONT.ROM", "authored ending font", rom, 288768);
    Mem_Free(rom);
    CHECK(Result_Ignore(FontAssets_Load(&m_Font)));
    m_Files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(m_Files, "", &m_Source, 0);
    Arena_Create(&m_Memory, "TH04 test", 64 * 1024 * 1024);
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Wait_BeginApplication();
    Wait_BeginProgram();
    Palette_Bind(Video_SetDac);
    const SETTINGS settings = { .rank = 1, .lives = 3, .bombs = 2 };
    Settings_Set(&settings);
    Session_Init();
    m_Session = TestSession_Edit();
    Session_BeginNormal(CHARACTER_REIMU, SHOT_A);
    const RUN_STATISTICS statistics = { .frames = 1000 };
    Session_EndGameplay(&statistics, END_SEQUENCE_GOOD);
}

static void M_Free(void)
{
    Arena_Free(&m_Memory);
    Text_ShutdownRam();
    Video_Shutdown();
    FontAssets_Free(&m_Font);
    Vfs_Destroy(m_Files);
    FontRegistry_Reset(false);
}

// Forgets the notices and stores sample, if any, as the tick's input.
static void M_Tick(const INPUT_SAMPLE *const sample)
{
    fake_Scene = (FAKE_SCENE) {};
    if (sample != nullptr) {
        Input_Store(sample);
    }
}

// Begins scene with sample, which runs its first update.
static void M_Begin(
    const SCENE_STRATEGY *const scene, const SCENE from,
    const INPUT_SAMPLE *const sample)
{
    memcpy(fake_Assets.opening.gaiji, m_Gaiji, sizeof(m_Gaiji));
    M_Tick(sample);
    CHECK(Result_Ignore(scene->begin(from)));
}

// Runs one update of scene with sample.
static void M_Step(
    const SCENE_STRATEGY *const scene, const INPUT_SAMPLE *const sample)
{
    M_Tick(sample);
    scene->update();
}

// Whether the last step failed: it shut the program down.
static bool M_Failed(void)
{
    return fake_Scene.notifies > 0 && fake_Scene.event == SCENE_EVENT_SHUTDOWN;
}

// Whether the last step completed the screen: it opened the next one.
static bool M_Done(void)
{
    return fake_Scene.notifies > 0 && fake_Scene.event != SCENE_EVENT_SHUTDOWN;
}

// Loads the cutscene and returns the file opens so far, then begins its
// scene with sample.
static unsigned M_Cutscene(const INPUT_SAMPLE *const sample)
{
    CUTSCENE_ASSETS *const assets = &fake_Assets.cutscene;
    CHECK(Result_Log(
        CutsceneAssets_Load(
            m_Files, &m_Font, Arena_Allocator(&m_Memory), assets),
        LOG_LEVEL_ERROR));
    const unsigned opens = m_Opens;
    M_Begin(&g_SceneCutscene, SCENE_ENDING, sample);
    return opens;
}

static void M_CutsceneEnd(void)
{
    g_SceneCutscene.end(SCENE_STAFF_ROLL);
}

TEST(cutscene_uses_fixed_quarter_stride_and_owned_row400_scratch)
{
    for (unsigned variant = 0; variant < 2; variant++) {
        M_Init();
        m_PictureWidth = 320;
        m_Script = variant == 0 ? "\\p,P.PI \\=1\\$" : "\\p,P.PI \\==1,1\\$";
        const INPUT_SAMPLE sample = { .cancel = true };
        const unsigned opens = M_Cutscene(&sample);
        CHECK(!M_Failed());
        CHECK(M_Done());
        CHECK_EQ_INT(m_Opens, opens);
        for (size_t row = 0; row < 200; row++) {
            CHECK_EQ_INT(
                g_Video->pages[0][(64 + row) * 640 + 160],
                M_Pixel(row * 640 + 320));
            CHECK_EQ_INT(
                g_Video->pages[1][(64 + row) * 640 + 160],
                M_Pixel(row * 640 + 320));
        }
        for (size_t page = 0; page < 2; page++) {
            for (size_t row = 64; row < 264; row++) {
                CHECK_EQ_INT(g_Video->pages[page][row * 640 + 159], 0);
                CHECK_EQ_INT(g_Video->pages[page][row * 640 + 480], 0);
            }
        }
        if (variant != 0) {
            CHECK_EQ_INT(
                g_Video->pages[0][400 * 640], M_Pixel(199 * 640 + 320));
        }
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        M_Step(&g_SceneCutscene, &sample);
        CHECK(!M_Failed() && M_Done());
        M_CutsceneEnd();
        M_Free();
    }
}

TEST(cutscene_retains_picture_metadata_and_failure_prefix)
{
    M_Init();
    m_Script = "\\p,P.PI \\p-\\pp\\p@\\$";
    const INPUT_SAMPLE sample = {};
    M_Cutscene(&sample);
    CHECK(M_Failed());
    CHECK_EQ_INT(g_Palette->colors[0][0], 0x70);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    const unsigned opens = m_Opens;
    M_Step(&g_SceneCutscene, &sample);
    CHECK(M_Failed());
    CHECK_EQ_INT(m_Opens, opens);
    M_CutsceneEnd();
    m_Script = "\\pp\\p@\\$";
    M_Cutscene(&sample);
    CHECK(!M_Failed() && M_Done());
    CHECK_EQ_INT(g_Palette->colors[0][0], 0);
    M_CutsceneEnd();
    M_Free();
}

TEST(cutscene_picture_masks_publish_each_wait_boundary)
{
    M_Init();
    m_Script = "\\p,P.PI \\==0,1\\k\\$";
    const INPUT_SAMPLE sample = {};
    M_Cutscene(&sample);
    CHECK(!M_Failed() && !M_Done());
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 160], 0);
    CHECK_EQ_INT(g_Video->pages[0][65 * 640 + 163], M_Pixel(640 + 3));
    CHECK_EQ_INT(g_Video->pages[0][67 * 640 + 161], M_Pixel(3 * 640 + 1));
    for (size_t phase = 1; phase <= 4; phase++) {
        Wait_VSync();
        M_Step(&g_SceneCutscene, &sample);
        CHECK(!M_Failed() && !M_Done());
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 160], M_Pixel(0));
        CHECK_EQ_INT(
            g_Video->pages[0][64 * 640 + 162], phase >= 2 ? M_Pixel(2) : 0);
        CHECK_EQ_INT(
            g_Video->pages[0][64 * 640 + 161], phase >= 3 ? M_Pixel(1) : 0);
        CHECK_EQ_INT(
            g_Video->pages[0][64 * 640 + 163], phase >= 4 ? M_Pixel(3) : 0);
        CHECK_EQ_INT(
            g_Video->pages[1][64 * 640 + 162],
            g_Video->pages[0][64 * 640 + 162]);
        CHECK_EQ_INT(g_Video->pages[0][400 * 640], M_Pixel(199 * 640));
    }
    M_CutsceneEnd();
    M_Free();
}

TEST(cutscene_two_byte_units_gaiji_alias_and_actual_effect_use)
{
    M_Init();
    m_Script = "\\b0ABCD\\k\\$";
    const INPUT_SAMPLE sample = {};
    M_Cutscene(&sample);
    CHECK(!M_Failed() && !M_Done());
    for (size_t x = 80; x <= 104; x += 8) {
        CHECK_EQ_INT(g_Video->pages[1][320 * 640 + x], 15);
    }
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 0);
    M_CutsceneEnd();
    m_Script = "\\b999\\ga256\\k\\$";
    M_Cutscene(&sample);
    CHECK(!M_Failed() && !M_Done());
    CHECK_EQ_INT(g_Video->pages[1][320 * 640 + 80], 15);
    M_CutsceneEnd();
    m_Script = "\\b8AB\\$";
    M_Cutscene(&sample);
    CHECK(M_Failed());
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    M_CutsceneEnd();
    M_Free();
}

TEST(cutscene_quarter_failure_preserves_owned_prefix)
{
    M_Init();
    m_PictureHeight = 199;
    m_Script = "\\p,P.PI \\=0\\$";
    const INPUT_SAMPLE sample = {};
    M_Cutscene(&sample);
    CHECK(M_Failed());
    CHECK_EQ_INT(g_Video->pages[0][(64 + 198) * 640 + 160], M_Pixel(198 * 640));
    CHECK_EQ_INT(g_Video->pages[0][(64 + 199) * 640 + 160], 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    M_CutsceneEnd();
    M_Free();
}

TEST(cutscene_force_effect_aliases_and_raw_fade_boundary)
{
    M_Init();
    m_Audio.music = MUSIC_FM86;
    m_Audio.effects = EFFECTS_FM;
    m_Script = "\\e256\\e511\\fm4\\fm999\\$";
    const INPUT_SAMPLE sample = {};
    M_Cutscene(&sample);
    CHECK(M_Failed());
    CHECK_EQ_INT(m_EffectResets, 2);
    CHECK_EQ_INT(m_EffectUpdates, 2);
    CHECK_EQ_INT(m_Effect, 0);
    CHECK_EQ_INT(m_Fade, 4);
    M_CutsceneEnd();
    M_Free();
}

TEST(ending_loaders_report_missing_and_short_files)
{
    M_Init();
    CUTSCENE_ASSETS cutscene;
    m_Missing = "op/_ED101.TXT";
    CHECK(!Result_Ignore(CutsceneAssets_Load(
        m_Files, &m_Font, Arena_Allocator(&m_Memory), &cutscene)));
    STAFF_ROLL_ASSETS staff;
    m_Missing = "op/SFF9B.CDG";
    CHECK(!Result_Ignore(
        StaffRollAssets_Load(m_Files, Arena_Allocator(&m_Memory), &staff)));
    VERDICT_ASSETS verdict;
    m_Missing = nullptr;
    m_ShortCommentary = true;
    CHECK(!Result_Ignore(VerdictAssets_Load(
        m_Files, &m_Font, Arena_Allocator(&m_Memory), &verdict)));
    CONGRATULATIONS_ASSETS congratulations;
    m_Missing = "op/CONG14.PI";
    CHECK(!Result_Ignore(CongratulationsAssets_Load(
        m_Files, Arena_Allocator(&m_Memory), &congratulations)));
    M_Free();
}

TEST(verdict_publishes_completion_only_during_drawing)
{
    M_Init();
    VERDICT_ASSETS *const assets = &fake_Assets.verdict;
    CHECK(Result_Ignore(VerdictAssets_Load(
        m_Files, &m_Font, Arena_Allocator(&m_Memory), assets)));
    m_Session->score[7] = 255;
    const unsigned opens = m_Opens;
    const INPUT_SAMPLE empty = {};
    M_Begin(&g_SceneVerdict, SCENE_STAFF_ROLL, &empty);
    CHECK(!M_Done());
    CHECK_EQ_INT(m_Session->statistics.stage_frames, 0);
    for (unsigned edge = 0; edge < 160; edge++) {
        Wait_VSync();
        M_Step(&g_SceneVerdict, &empty);
        CHECK(!M_Done());
    }
    CHECK_EQ_INT(m_Session->statistics.stage_frames, 44000);
    const INPUT_SAMPLE pressed = { .shot = true };
    bool complete = false;
    for (unsigned edge = 0; edge < 100 && !complete; edge++) {
        Wait_VSync();
        M_Step(&g_SceneVerdict, &pressed);
        complete = M_Done();
    }
    CHECK(complete);
    M_Step(&g_SceneVerdict, &empty);
    CHECK(M_Done());
    CHECK_EQ_INT(m_Opens, opens);
    g_SceneVerdict.end(SCENE_CONGRATULATIONS);
    M_Free();
}

TEST(congratulations_uses_extra_sequence_and_requires_release_then_press)
{
    M_Init();
    CONGRATULATIONS_ASSETS *const assets = &fake_Assets.congratulations;
    CHECK(Result_Ignore(CongratulationsAssets_Load(
        m_Files, Arena_Allocator(&m_Memory), assets)));
    m_Session->end_sequence = END_SEQUENCE_EXTRA;
    m_Session->stage = STAGE_ONE;
    m_Session->character = CHARACTER_MARISA;
    const INPUT_SAMPLE pressed = { .shot = true };
    M_Begin(&g_SceneCongratulations, SCENE_NAME_ENTRY, &pressed);
    CHECK(!M_Done());
    CHECK_EQ_INT(g_Video->pages[0][0], 10);
    for (unsigned edge = 0; edge < 30; edge++) {
        Wait_VSync();
        M_Step(&g_SceneCongratulations, &pressed);
        CHECK(!M_Done());
    }
    const INPUT_SAMPLE empty = {};
    for (unsigned edge = 0; edge < 2; edge++) {
        Wait_VSync();
        M_Step(&g_SceneCongratulations, &empty);
        CHECK(!M_Done());
    }
    bool complete = false;
    for (unsigned edge = 0; edge < 100 && !complete; edge++) {
        Wait_VSync();
        M_Step(&g_SceneCongratulations, &pressed);
        complete = M_Done();
    }
    CHECK(complete);
    M_Step(&g_SceneCongratulations, &empty);
    CHECK(M_Done());
    g_SceneCongratulations.end(SCENE_VERDICT);
    M_Free();
}

TEST(staff_roll_waits_for_resident_measures)
{
    M_Init();
    STAFF_ROLL_ASSETS *const assets = &fake_Assets.staff_roll;
    CHECK(Result_Ignore(
        StaffRollAssets_Load(m_Files, Arena_Allocator(&m_Memory), assets)));
    m_Audio.music = MUSIC_FM86;
    M_Begin(&g_SceneStaffRoll, SCENE_CUTSCENE, nullptr);
    for (unsigned edge = 0; edge < 240; edge++) {
        if (edge > 0) {
            M_Step(&g_SceneStaffRoll, nullptr);
        }
        CHECK(!M_Failed() && !M_Done());
        Wait_VSync();
    }
    CHECK_EQ_INT(m_Songs, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    const unsigned opens = m_Opens;
    m_Measure = 48;
    bool complete = false;
    for (unsigned edge = 0; edge < 2200 && !complete; edge++) {
        M_Step(&g_SceneStaffRoll, nullptr);
        CHECK(!M_Failed());
        complete = M_Done();
        Wait_VSync();
    }
    CHECK(complete);
    CHECK_EQ_INT(m_Opens, opens);
    M_Step(&g_SceneStaffRoll, nullptr);
    CHECK(!M_Failed() && M_Done());
    g_SceneStaffRoll.end(SCENE_VERDICT);
    M_Free();
}

static void M_SceneRun(const INPUT_SAMPLE *const sample)
{
    Input_Clear();
    if (sample != nullptr) {
        Input_Store(sample);
    }
    memcpy(fake_Assets.opening.gaiji, m_Gaiji, sizeof(m_Gaiji));
    fake_Scene = (FAKE_SCENE) {};
}

static void M_SceneUpdate(
    const SCENE_STRATEGY *const scene, const INPUT_SAMPLE *const sample)
{
    Wait_VSync();
    if (sample != nullptr) {
        Input_Store(sample);
    }
    scene->update();
}

TEST(cutscene_and_staff_roll_scenes_open_the_next_screen)
{
    M_Init();
    m_PictureWidth = 320;
    m_Script = "\\p,P.PI \\=1\\$";
    CUTSCENE_ASSETS *const cutscene = &fake_Assets.cutscene;
    CHECK(Result_Ignore(CutsceneAssets_Load(
        m_Files, &m_Font, Arena_Allocator(&m_Memory), cutscene)));
    const INPUT_SAMPLE cancel = { .cancel = true };
    M_SceneRun(&cancel);
    CHECK(Result_Ignore(g_SceneCutscene.begin(SCENE_ENDING)));
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_STAFF_ROLL);
    g_SceneCutscene.end(SCENE_STAFF_ROLL);

    STAFF_ROLL_ASSETS *const staff = &fake_Assets.staff_roll;
    CHECK(Result_Ignore(
        StaffRollAssets_Load(m_Files, Arena_Allocator(&m_Memory), staff)));
    m_Audio.music = MUSIC_FM86;
    M_SceneRun(nullptr);
    CHECK(Result_Ignore(g_SceneStaffRoll.begin(SCENE_CUTSCENE)));
    for (unsigned edge = 0; edge < 240; edge++) {
        M_SceneUpdate(&g_SceneStaffRoll, nullptr);
    }
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    m_Measure = 48;
    for (unsigned edge = 0; edge < 2200 && fake_Scene.notifies == 0; edge++) {
        M_SceneUpdate(&g_SceneStaffRoll, nullptr);
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_VERDICT);
    g_SceneStaffRoll.end(SCENE_VERDICT);
    M_Free();
}

// Sets the ending and rank, then checks what one more update of a
// finished screen opens and whether it fades the song.
static void M_CheckNext(
    const SCENE_STRATEGY *const scene, const END_SEQUENCE sequence,
    const int32_t rank, const SCENE_EVENT event, const int8_t fade)
{
    TestSession_Edit()->end_sequence = sequence;
    TestSession_Edit()->options.rank = rank;
    fake_Scene.notifies = 0;
    m_Fade = 0;
    scene->update();
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, event);
    CHECK_EQ_INT(m_Fade, fade);
}

TEST(verdict_and_congratulations_scenes_choose_by_the_ending)
{
    M_Init();
    VERDICT_ASSETS *const verdict = &fake_Assets.verdict;
    CHECK(Result_Ignore(VerdictAssets_Load(
        m_Files, &m_Font, Arena_Allocator(&m_Memory), verdict)));
    m_Session->score[7] = 255;
    const INPUT_SAMPLE empty = {};
    const INPUT_SAMPLE pressed = { .shot = true };
    M_SceneRun(&empty);
    CHECK(Result_Ignore(g_SceneVerdict.begin(SCENE_STAFF_ROLL)));
    for (unsigned edge = 0; edge < 160; edge++) {
        M_SceneUpdate(&g_SceneVerdict, &empty);
    }
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    for (unsigned edge = 0; edge < 100 && fake_Scene.notifies == 0; edge++) {
        M_SceneUpdate(&g_SceneVerdict, &pressed);
    }
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_CONGRATULATIONS);
    const SCENE_STRATEGY *const scene = &g_SceneVerdict;
    const SCENE_EVENT congratulations = SCENE_EVENT_OPEN_CONGRATULATIONS;
    const SCENE_EVENT delay = SCENE_EVENT_ENTER_SCORE;
    M_CheckNext(scene, END_SEQUENCE_GOOD, 1, congratulations, 0);
    M_CheckNext(scene, END_SEQUENCE_BAD, 0, congratulations, 0);
    M_CheckNext(scene, END_SEQUENCE_BAD, 1, delay, 4);
    M_CheckNext(scene, END_SEQUENCE_SCORE, 1, SCENE_EVENT_DONE, 4);
    g_SceneVerdict.end(SCENE_CONGRATULATIONS);

    CONGRATULATIONS_ASSETS *const congrats = &fake_Assets.congratulations;
    CHECK(Result_Ignore(CongratulationsAssets_Load(
        m_Files, Arena_Allocator(&m_Memory), congrats)));
    m_Session->end_sequence = END_SEQUENCE_EXTRA;
    m_Session->stage = STAGE_ONE;
    m_Session->character = CHARACTER_MARISA;
    M_SceneRun(&pressed);
    CHECK(Result_Ignore(g_SceneCongratulations.begin(SCENE_NAME_ENTRY)));
    for (unsigned edge = 0; edge < 30; edge++) {
        M_SceneUpdate(&g_SceneCongratulations, &pressed);
    }
    for (unsigned edge = 0; edge < 2; edge++) {
        M_SceneUpdate(&g_SceneCongratulations, &empty);
    }
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    for (unsigned edge = 0; edge < 100 && fake_Scene.notifies == 0; edge++) {
        M_SceneUpdate(&g_SceneCongratulations, &pressed);
    }
    const SCENE_STRATEGY *const next = &g_SceneCongratulations;
    M_CheckNext(next, END_SEQUENCE_EXTRA, 1, SCENE_EVENT_OPEN_VERDICT, 0);
    M_CheckNext(next, END_SEQUENCE_GOOD, 1, delay, 4);
    g_SceneCongratulations.end(SCENE_VERDICT);
    M_Free();
}

TEST(verdict_takes_a_commentary_record_from_the_overlay)
{
    M_Init();
    m_OverlayPath = "op/_UDE.TXT.lines";
    m_Overlay = "0\tXYZ\n";
    VERDICT_ASSETS assets;
    CHECK(Result_Log(
        VerdictAssets_Load(
            m_Files, &m_Font, Arena_Allocator(&m_Memory), &assets),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(assets.data->commentary[0].count, 3);
    CHECK_EQ_INT(assets.data->commentary[1].count, 28);
    M_Free();
}

TEST(cutscene_overlay_replaces_one_text_run_and_adds_lines)
{
    M_Init();
    m_Script = "AB\\nCD\\k\\$";
    m_OverlayPath = "op/_ED000.TXT.lines";
    m_Overlay = "1\tX\\nY\n";
    CUTSCENE_ASSETS assets;
    CHECK(Result_Log(
        CutsceneAssets_Load(
            m_Files, &m_Font, Arena_Allocator(&m_Memory), &assets),
        LOG_LEVEL_ERROR));
    const CUT_COMMANDS *const commands =
        &assets.data->scripts[0][0][0].commands;
    static const CUT_COMMAND_KIND expected[] = {
        CUT_TEXT, CUT_LINE, CUT_SKIP, CUT_TEXT,
        CUT_LINE, CUT_TEXT, CUT_KEY,  CUT_STOP,
    };
    CHECK_EQ_INT(commands->count, (int32_t)ARRAY_SIZE(expected));
    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        CHECK_EQ_INT(commands->items[i].kind, expected[i]);
    }
    CHECK_EQ_INT(commands->items[0].text.count, 2);
    CHECK_EQ_INT(commands->items[3].text.count, 1);
    CHECK_EQ_INT(commands->items[5].text.count, 1);
    const CUT_COMMANDS *const other = &assets.data->scripts[0][0][1].commands;
    CHECK_EQ_INT(other->count, 5);
    M_Free();
}
