#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/assets/loaders/cutscene.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/scenes/all_cast.h"
#include "th05/scenes/cutscene.h"
#include "th05/scenes/staff_roll.h"
#include "th05/scenes/verdict.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/arena.h"
#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static VFS *m_Files;
static TEXT_FONT m_Font;
static ARENA m_Memory;
static SESSION *m_Session;
static const char *m_Script;
// Names the one overlay that the files have, with its text, or nullptr.
static const char *m_OverlayPath;
static const char *m_Overlay;
static char m_Named[CUT_ENDING_COUNT][CHARACTER_COUNT][16];
static unsigned m_Opens;
static int16_t m_Effect;
// count1 on the verdict's last idle frame.
static uint16_t m_IdleCount1;

bool Audio_IsMusicOn(void)
{
    return false;
}

bool Audio_AreEffectsOn(void)
{
    return true;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    *out = MUSIC_ED00;
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
}

void Audio_StopSong(void)
{
}

void Audio_StartSong(void)
{
}

void Audio_FadeSong(const int8_t speed)
{
}

uint16_t Audio_GetSongMeasure(void)
{
    return 0;
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
    m_Effect = id;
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
    if (Str_EndsWith(path, ".lines")) {
        Reader_OpenBuffer(out, m_Overlay, strlen(m_Overlay), path);
        return OK;
    }
    m_Opens++;
    FAIL_IF(!Str_StartsWith(path, "op/_ed"), "Unexpected file %s", path);
    const char *script = m_Script;
    if (script == nullptr) {
        // Each ending names itself by its sound effect, 4 * ending + character.
        const size_t ending = (size_t)(path[6] - '0');
        const size_t character = (size_t)(path[7] - '0');
        FAIL_IF(
            ending >= CUT_ENDING_COUNT || character >= CHARACTER_COUNT,
            "Unexpected file %s", path);
        char *const named = m_Named[ending][character];
        snprintf(
            named, sizeof(m_Named[0][0]), "\\e%zu\\$", ending * 4 + character);
        script = named;
    }
    Reader_OpenBuffer(out, script, strlen(script), path);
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

static void M_Init(const char *const script)
{
    m_Script = script;
    m_OverlayPath = nullptr;
    m_Overlay = nullptr;
    m_Opens = 0;
    m_Effect = -1;
    Input_Clear();
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "authored ending font", rom, 288768);
    Mem_Free(rom);
    CHECK(Result_Ignore(FontAssets_Load(&m_Font)));
    m_Files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(m_Files, "", &m_Source, 0);
    Arena_Create(&m_Memory, "TH05 test", 64 * 1024 * 1024);
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Wait_BeginApplication();
    Wait_BeginProgram();
    Palette_Bind(Video_SetDac);
    const SETTINGS settings = { .rank = 1, .lives = 3, .bombs = 2 };
    Settings_Set(&settings);
    Session_Init();
    m_Session = TestSession_Edit();
    Session_BeginNormal(CHARACTER_MARISA);
    m_Session->end_sequence = END_SEQUENCE_GOOD;
    memset(fake_Assets.opening.gaiji, 0, sizeof(fake_Assets.opening.gaiji));
    fake_Assets.opening.gaiji[0x1c].rows[0] = 0x8000;
}

static void M_Free(void)
{
    g_SceneCutscene.end(SCENE_NAME_ENTRY);
    Arena_Free(&m_Memory);
    Text_ShutdownRam();
    Video_Shutdown();
    FontAssets_Free(&m_Font);
    Vfs_Destroy(m_Files);
    FontRegistry_Reset(false);
}

static RESULT M_Load(void)
{
    return CutsceneAssets_Load(
        m_Files, &m_Font, Arena_Allocator(&m_Memory), &fake_Assets.cutscene);
}

// Runs one frame of the cutscene with sample, beginning it when begin.
static void M_Frame(const INPUT_SAMPLE *const sample, const bool begin)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(sample);
    if (begin) {
        CHECK(Result_Ignore(g_SceneCutscene.begin(SCENE_ENDING)));
    } else {
        Wait_VSync();
        g_SceneCutscene.update();
    }
}

static bool M_Rolled(void)
{
    return fake_Scene.notifies == 1
        && fake_Scene.event == SCENE_EVENT_OPEN_STAFF_ROLL;
}

static uint8_t M_Pixel(const uint8_t page, const int16_t x, const int16_t y)
{
    return g_Video->pages[page][y * VIDEO_WIDTH + x];
}

TEST(cutscene_loads_every_ending_and_requires_a_stop)
{
    M_Init("\\$");
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(m_Opens, CUT_ENDING_COUNT * CHARACTER_COUNT);
    M_Free();
    M_Init("\\c1");
    CHECK(!Result_Ignore(M_Load()));
    M_Free();
}

TEST(cutscene_flips_the_box_and_waits_for_a_key)
{
    M_Init("\\s\\$");
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    Video_AccessPage(1);
    Video_WritePixel(320 * VIDEO_WIDTH + 80, 0, 5);
    Video_WritePixel(320 * VIDEO_WIDTH + 82, 0, 6);
    const INPUT_SAMPLE idle = {};
    M_Frame(&idle, true);
    CHECK_EQ_INT(M_Pixel(0, 80, 320), 5);
    CHECK_EQ_INT(M_Pixel(0, 82, 320), 0);
    for (unsigned frame = 0; frame < 16; frame++) {
        M_Frame(&idle, false);
        CHECK_EQ_INT(fake_Scene.notifies, 0);
    }
    CHECK_EQ_INT(M_Pixel(0, 82, 320), 6);
    CHECK_EQ_INT(M_Pixel(0, 576, 320), 15);
    const INPUT_SAMPLE ok = { .ok = true };
    M_Frame(&ok, false);
    CHECK(M_Rolled());
    CHECK_EQ_INT(M_Pixel(0, 576, 320), 0);
    CHECK_EQ_INT(M_Pixel(1, 80, 320), 0);
    M_Free();
}

TEST(cutscene_cancel_skips_the_waits)
{
    M_Init("\\s\\w100\\k\\e7\\$");
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    const INPUT_SAMPLE cancel = { .cancel = true };
    M_Frame(&cancel, true);
    for (unsigned frame = 0; frame < 4 && fake_Scene.notifies == 0; frame++) {
        M_Frame(&cancel, false);
    }
    CHECK(M_Rolled());
    CHECK_EQ_INT(m_Effect, 7);
    M_Free();
}

TEST(cutscene_puts_picture_quarters_on_both_pages)
{
    M_Init("\\p-\\=3\\$");
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    uint8_t *const pixels = Mem_AllocZ(VIDEO_VISIBLE_SIZE);
    pixels[200 * 640 + 320] = 9;
    pixels[399 * 640 + 639] = 4;
    CUT_COMMAND *const load =
        &fake_Assets.cutscene.scripts[CUT_ENDING_GOOD][CHARACTER_MARISA]
             .commands.items[0];
    load->kind = CUT_PICTURE_LOAD;
    load->picture = (PI_IMAGE) {
        .width = VIDEO_WIDTH,
        .height = VIDEO_HEIGHT,
        .pixels = pixels,
    };
    const INPUT_SAMPLE idle = {};
    M_Frame(&idle, true);
    CHECK_EQ_INT(M_Pixel(1, 160, 64), 0);
    M_Frame(&idle, false);
    CHECK(M_Rolled());
    for (uint8_t page = 0; page < 2; page++) {
        CHECK_EQ_INT(M_Pixel(page, 160, 64), 9);
        CHECK_EQ_INT(M_Pixel(page, 479, 263), 4);
    }
    Mem_Free(pixels);
    M_Free();
}

TEST(cutscene_plays_the_character_s_ending_of_the_route)
{
    // _ED0n is the bad ending, _ED1n the good one and _ED2n the Extra one;
    // the Extra ending goes on to the all cast, the others to the staff roll.
    static const struct {
        END_SEQUENCE sequence;
        int16_t ending;
        SCENE_EVENT next;
    } routes[] = {
        { END_SEQUENCE_BAD, 0, SCENE_EVENT_OPEN_STAFF_ROLL },
        { END_SEQUENCE_GOOD, 1, SCENE_EVENT_OPEN_STAFF_ROLL },
        { END_SEQUENCE_EXTRA, 2, SCENE_EVENT_OPEN_ALL_CAST },
    };
    for (size_t i = 0; i < ARRAY_SIZE(routes); i++) {
        for (CHARACTER character = 0; character < CHARACTER_COUNT;
             character++) {
            M_Init(nullptr);
            CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
            m_Session->character = character;
            m_Session->end_sequence = routes[i].sequence;
            const INPUT_SAMPLE idle = {};
            M_Frame(&idle, true);
            for (unsigned frame = 0; frame < 4 && fake_Scene.notifies == 0;
                 frame++) {
                M_Frame(&idle, false);
            }
            CHECK_EQ_INT(fake_Scene.notifies, 1);
            CHECK_EQ_INT(fake_Scene.event, routes[i].next);
            CHECK_EQ_INT(m_Effect, routes[i].ending * 4 + (int16_t)character);
            M_Free();
        }
    }
}

TEST(cutscene_opens_the_all_cast_after_the_extra_ending)
{
    M_Init("\\$");
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    m_Session->end_sequence = END_SEQUENCE_EXTRA;
    const INPUT_SAMPLE idle = {};
    M_Frame(&idle, true);
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_ALL_CAST);
    M_Free();
}

TEST(all_cast_shows_every_screen_then_opens_the_verdict)
{
    M_Init("\\$");
    uint8_t *const pixels = Mem_AllocZ(VIDEO_VISIBLE_SIZE);
    pixels[320] = 9;
    const PI_IMAGE picture = {
        .width = VIDEO_WIDTH,
        .height = VIDEO_HEIGHT,
        .pixels = pixels,
    };
    const TEXT_GLYPH glyph = { .rows = { 0x8000 }, .advance = 16 };
    ALL_CAST_ASSETS *const assets = &fake_Assets.all_cast;
    memset(assets, 0, sizeof(*assets));
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t screen = 0; screen < ALL_CAST_SCREENS; screen++) {
            assets->screens[character][screen] = &picture;
        }
    }
    for (size_t i = 0; i < ALL_CAST_LINES; i++) {
        assets->lines[i] = (FONTS_TEXT) { .glyphs = &glyph, .count = 1 };
    }
    fake_Scene = (FAKE_SCENE) {};
    CHECK(Result_Ignore(g_SceneAllCast.begin(SCENE_CUTSCENE)));
    unsigned frames = 0;
    while (fake_Scene.notifies == 0 && frames < 100000) {
        Wait_VSync();
        g_SceneAllCast.update();
        frames++;
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_VERDICT);
    CHECK(frames > 1000);
    CHECK_EQ_INT(M_Pixel(0, 160, 100), 9);
    CHECK_EQ_INT(M_Pixel(0, 64, 96), 15);
    CHECK_EQ_INT(M_Pixel(0, 0, 0), 14);
    g_SceneAllCast.end(SCENE_NAME_ENTRY);
    Mem_Free(pixels);
    M_Free();
}

// Runs the verdict until it notifies, pressing OK after 200 frames.
static void M_RunVerdict(void)
{
    uint8_t *const pixels = Mem_AllocZ(VIDEO_VISIBLE_SIZE);
    VERDICT_DATA data = {};
    data.picture = (PI_IMAGE) {
        .width = VIDEO_WIDTH,
        .height = VIDEO_HEIGHT,
        .pixels = pixels,
    };
    fake_Assets.verdict.data = &data;
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE idle = {};
    const INPUT_SAMPLE ok = { .ok = true };
    Input_Store(&idle);
    CHECK(Result_Ignore(g_SceneVerdict.begin(SCENE_ALL_CAST)));
    for (unsigned frame = 0; frame < 400 && fake_Scene.notifies == 0; frame++) {
        Input_Store(frame < 200 ? &idle : &ok);
        Wait_VSync();
        g_SceneVerdict.update();
        if (frame == 199) {
            m_IdleCount1 = g_WaitVSync->count1;
        }
    }
    g_SceneVerdict.end(SCENE_NAME_ENTRY);
    fake_Assets.verdict.data = nullptr;
    Mem_Free(pixels);
}

TEST(verdict_enters_the_score_after_the_extra_ending)
{
    M_Init("\\$");
    m_Session->stage = STAGE_EXTRA;
    m_Session->end_sequence = END_SEQUENCE_EXTRA;
    M_RunVerdict();
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_ENTER_SCORE);
    CHECK_EQ_INT(g_Session->statistics.stage_frames, 12800);
    M_Free();
}

TEST(verdict_returns_to_op_after_the_score_route)
{
    M_Init("\\$");
    m_Session->end_sequence = END_SEQUENCE_SCORE;
    m_Session->statistics.stage_frames = 1000;
    m_Session->seed = 72;
    Random_Seed(1593516054);
    M_RunVerdict();
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    CHECK_EQ_INT(g_Session->statistics.stage_frames, 1000);
    CHECK_EQ_INT(g_Random->seed, 72);
    // The key wait counts on from the 64-frame delay without restarting it.
    CHECK(m_IdleCount1 > 64);
    M_Free();
}

// The zero of the first two stage scores, in the staff roll's color 13.
static bool M_ShowsStageScores(const uint8_t page)
{
    return M_Pixel(page, 288, 80) == 13 && M_Pixel(page, 288, 112) == 13;
}

TEST(staff_roll_scrolls_to_the_stage_scores_and_enters_the_score)
{
    M_Init("\\$");
    fake_Assets.opening.gaiji[0xa0].rows[0] = 0x8000;
    VERDICT_DATA data = {};
    fake_Assets.verdict.data = &data;
    SPRITE_PIXEL *const pixels = Mem_AllocZ(32 * 32 * sizeof(SPRITE_PIXEL));
    for (size_t i = 0; i < 32 * 32; i++) {
        pixels[i].color = 7;
    }
    STAFF_ROLL_ASSETS *const assets = &fake_Assets.staff_roll;
    for (size_t i = 0; i < STAFF_ROLL_PICTURES; i++) {
        assets->pictures[i] = (SPRITE_BANK) {
            .width = 32,
            .height = 32,
            .count = 1,
            .layout = CDG_COLORS,
            .pixels = pixels,
        };
    }
    uint8_t *const cels = Mem_AllocZ(8 * 40);
    for (size_t i = 0; i < 8; i++) {
        cels[i * 40] = 0x80;
        cels[i * 40 + 1] = 2;
        cels[i * 40 + 2] = 0x80;
    }
    uint8_t *const orb = Mem_AllocZ(4 * 32 * 32);
    assets->particles = (BFNT_PATTERN_BANK) {
        .width = 8,
        .height = 8,
        .count = 8,
        .bytes = cels,
    };
    assets->orb = (BFNT) {
        .width = 32,
        .height = 32,
        .count = 4,
        .bits_per_pixel = 4,
        .pixels = orb,
    };
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE ok = { .ok = true };
    Input_Store(&ok);
    CHECK(Result_Ignore(g_SceneStaffRoll.begin(SCENE_CUTSCENE)));
    unsigned frames = 0;
    while (fake_Scene.notifies == 0 && frames < 20000) {
        Wait_VSync();
        g_SceneStaffRoll.update();
        frames++;
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_ENTER_SCORE);
    CHECK(frames > 5000);
    CHECK_EQ_INT(g_Session->statistics.stage_frames, 46000);
    // The last scroll step reached one page; the other is a step behind.
    CHECK(M_ShowsStageScores(0) || M_ShowsStageScores(1));
    for (uint8_t page = 0; page < 2; page++) {
        CHECK_EQ_INT(M_Pixel(page, 0, 0), 1);
        CHECK_EQ_INT(M_Pixel(page, 176, 368), 7);
    }
    g_SceneStaffRoll.end(SCENE_NAME_ENTRY);
    memset(assets, 0, sizeof(*assets));
    fake_Assets.verdict.data = nullptr;
    Mem_Free(orb);
    Mem_Free(cels);
    Mem_Free(pixels);
    M_Free();
}

TEST(cutscene_overlay_replaces_one_text_run_and_adds_lines)
{
    M_Init("AB\\nCD\\k\\$");
    m_OverlayPath = "op/_ED01.TXT.lines";
    m_Overlay = "1\tX\\nY\n";
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    const CUT_COMMANDS *const commands =
        &fake_Assets.cutscene.scripts[0][1].commands;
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
    CHECK_EQ_INT(commands->items[3].code, 0);
    const CUT_COMMANDS *const other =
        &fake_Assets.cutscene.scripts[0][0].commands;
    CHECK_EQ_INT(other->count, 5);
    M_Free();
}
