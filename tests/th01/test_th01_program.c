#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th01/th01_assets.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/data.h"
#include "th01/assets/loaders/ending.h"
#include "th01/assets/loaders/options.h"
#include "th01/assets/loaders/title.h"
#include "th01/high_scores.h"
#include "th01/program.h"
#include "th01/scene.h"
#include "th01/scenes/ending.h"
#include "th01/scenes/options.h"
#include "th01/scenes/title.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/settings.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/io/reader.h"
#include "core/text/font_registry.h"
#include "core/text/font_rom.h"
#include "core/vfs.h"
#include "pc98/vsync.h"
#include "pc98/zun/bfnt.h"

#include <string.h>

// Marks that the faked title notifies nothing.
#define M_NO_EVENT ((SCENE_EVENT) - 1)

struct GFX_TEXTURE {
    bool alive;
};

typedef struct {
    bool in_tick;
    bool finish_score;
    bool finish_ending;
    bool queue_on_quit;
    bool fail_save;
    int asset_step;
    int fail_asset;
    int texture_step;
    int fail_texture;
    int textures_live;
    int flush_calls;
    int written;
    int opening_begins;
    int score_begins, score_ticks, ending_begins, ending_ticks, ending_clears,
        switch_begins;
    // The event that the faked title notifies on its next update.
    SCENE_EVENT title_event;
    HIGH_SCORES_CONTEXT score_context;
    HIGH_SCORE score_entry;
    HIGH_SCORES *high_scores;
    const ARENA *arena;
    GFX_TEXTURE textures[2];
} MAIN_FIXTURE;

static MAIN_FIXTURE m_Fixture;

static END_RESULT m_EndResult;
const END_RESULT *const g_EndResult = &m_EndResult;

static RESULT M_Asset(void)
{
    CHECK(!m_Fixture.in_tick);
    m_Fixture.asset_step++;
    FAIL_IF(
        m_Fixture.asset_step == m_Fixture.fail_asset, "authored load failure");
    return OK;
}

// Returns a VFS over a test directory of its own, with an empty TOUHOU.DAT
// in the game files.
static VFS *M_Files(const char *const name, const bool data)
{
    char *const directory = TestDir_Prepare(name);
    if (data) {
        char *const path = TestDir_Join(directory, "TOUHOU.DAT");
        TestDir_Write(path, "", 0);
        Mem_Free(path);
    }
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    CHECK(IS_OK(Vfs_MountDir(vfs, "", directory, 0, false)));
    Mem_Free(directory);
    return vfs;
}

VFS *Shell_GetFiles(void)
{
    static VFS *files;
    CHECK(!m_Fixture.in_tick);
    if (files == nullptr) {
        files = M_Files("files", true);
    }
    return files;
}

VFS *Shell_GetUserFiles(void)
{
    static VFS *files;
    CHECK(!m_Fixture.in_tick);
    if (files == nullptr) {
        files = M_Files("user", false);
    }
    return files;
}

bool Shell_GetKeyPress(INPUT_BINDING *key)
{
    return false;
}

RESULT Bfnt_Load(READER *reader, const ALLOCATOR *allocator, BFNT *out)
{
    MUST(M_Asset());
    *out = (BFNT) {
        .width = 64,
        .height = 16,
        .count = 16,
        .bits_per_pixel = 4,
        .has_palette = true,
        .pixels = Allocator_AllocZ(allocator, 64 * 16 * 16),
    };
    return OK;
}

RESULT Data_MountArchive(VFS *vfs)
{
    return M_Asset();
}

RESULT TitleAssets_Load(
    VFS *vfs, const FONT_ROM *rom, const ALLOCATOR *allocator,
    TITLE_ASSETS *out)
{
    return M_Asset();
}

RESULT OptionsAssets_Load(
    const FONT_ROM *rom, const ALLOCATOR *allocator, OPTIONS_ASSETS *out)
{
    return OK;
}

RESULT GameplayAssets_Load(
    VFS *vfs, const FONT_ROM *rom, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out)
{
    MUST(M_Asset());
    *out = *Th01TestAssets_Create(allocator);
    m_Fixture.arena = allocator->context;
    return OK;
}

static HIGH_SCORES m_Saves;

RESULT Saves_LoadHighScores(VFS *original, VFS *user_files, HIGH_SCORES *out)
{
    CHECK(!m_Fixture.in_tick);
    *out = (HIGH_SCORES) {};
    m_Fixture.high_scores = out;
    return OK;
}

RESULT Saves_SaveHighScores(HIGH_SCORES *high_scores)
{
    m_Fixture.flush_calls++;
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        if (high_scores->pending[difficulty]) {
            m_Fixture.written++;
            high_scores->pending[difficulty] = false;
        }
    }
    FAIL_IF(m_Fixture.fail_save, "authored save failure");
    return OK;
}

RESULT HighScores_LoadAssets(
    VFS *vfs, VFS *user_files, const FONT_ROM *rom, const ALLOCATOR *allocator,
    HIGH_SCORES_ASSETS *out)
{
    MUST(Saves_LoadHighScores(vfs, user_files, &m_Saves));
    return M_Asset();
}

void HighScores_SyncSession(void)
{
    TestSession_Edit()->table_high_score =
        (uint32_t)m_Saves.lists[g_Session->settings.difficulty]
            .entries[0]
            .score;
}

RESULT HighScores_FlushSaves(void)
{
    return Saves_SaveHighScores(&m_Saves);
}

RESULT EndingAssets_Load(
    VFS *vfs, const FONT_ROM *rom, const ALLOCATOR *allocator,
    ENDING_ASSETS *out)
{
    return M_Asset();
}

static RESULT M_TitleBegin(const SCENE from)
{
    m_Fixture.opening_begins++;
    return OK;
}

static void M_TitleUpdate(void)
{
    const SCENE_EVENT event = m_Fixture.title_event;
    m_Fixture.title_event = M_NO_EVENT;
    if (event == SCENE_EVENT_START) {
        Session_Reseed(1);
        Session_Begin(SESSION_START, g_Settings);
        HighScores_SyncSession();
    } else if (event == SCENE_EVENT_SHUTDOWN && m_Fixture.queue_on_quit) {
        m_Fixture.high_scores->pending[0] = true;
    }
    if (event != M_NO_EVENT) {
        Scene_Notify(event);
    }
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_TitleBegin,
    .update = M_TitleUpdate,
};

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_TitleBegin,
    .update = M_TitleUpdate,
};

const MENU_STRATEGY g_TitleMenu = {
    .edge_keys = true,
};

void HighScores_End(void)
{
}

void HighScores_Begin(
    const HIGH_SCORES_ASSETS *assets, HIGH_SCORES_CONTEXT context,
    int32_t difficulty, const HIGH_SCORE *entry)
{
    m_Fixture.score_context = context;
    m_Fixture.score_entry = *entry;
    m_Fixture.score_begins++;
}

bool HighScores_Tick(const INPUT_SAMPLE *input)
{
    m_Fixture.score_ticks++;
    if (m_Fixture.finish_score) {
        m_Fixture.high_scores->pending[0] = true;
    }
    return m_Fixture.finish_score;
}

void Ending_Shutdown(void)
{
    memset(&m_EndResult, 0, sizeof(m_EndResult));
}

static RESULT M_EndingInit(void)
{
    memset(&m_EndResult, 0, sizeof(m_EndResult));
    return OK;
}

static bool M_EndingTick(void)
{
    m_Fixture.ending_ticks++;
    return m_Fixture.finish_ending;
}

static RESULT M_EndingBegin(const SCENE from)
{
    m_Fixture.ending_begins++;
    memset(&m_EndResult, 0, sizeof(m_EndResult));
    m_EndResult.route = SESSION_END_MAKAI;
    m_EndResult.score = 12345;
    m_EndResult.difficulty = 1;
    M_EndingTick();
    return OK;
}

static void M_EndingUpdate(void)
{
    if (M_EndingTick()) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .init = M_EndingInit,
    .begin = M_EndingBegin,
    .update = M_EndingUpdate,
};

void Ending_Clear(void)
{
    m_Fixture.ending_clears++;
}

void Ending_BeginSwitch(void)
{
    m_Fixture.switch_begins++;
}

bool Ending_SwitchTick(void)
{
    return true;
}

RESULT GfxTexture_CreateIndexed(
    int32_t width, int32_t height, GFX_TEXTURE **out)
{
    CHECK(!m_Fixture.in_tick);
    *out = nullptr;
    const int step = ++m_Fixture.texture_step;
    FAIL_IF(step == m_Fixture.fail_texture, "authored texture failure");
    CHECK(step >= 1 && step <= 2);
    *out = &m_Fixture.textures[step - 1];
    (*out)->alive = true;
    m_Fixture.textures_live++;
    return OK;
}

void GfxTexture_Free(GFX_TEXTURE *texture)
{
    if (texture != nullptr) {
        CHECK(texture->alive);
        texture->alive = false;
        m_Fixture.textures_live--;
    }
}

void GfxTexture_UploadIndices(
    GFX_TEXTURE *texture, GFX_RECT rect, const uint8_t *indices)
{
    CHECK(texture != nullptr && texture->alive);
}

void GfxTexture_UploadPalette(
    GFX_TEXTURE *texture, int32_t first, int32_t count, const GFX_COLOR *colors)
{
    CHECK(texture != nullptr && texture->alive);
}

void Gfx_DrawQuad(
    const GFX_STATE *state, GFX_TEXTURE *texture, const GFX_VERTEX vertices[4],
    uint64_t id)
{
    CHECK(texture != nullptr && texture->alive);
}

GFX_VIEW GfxView_GetScreen(void)
{
    return (GFX_VIEW) {};
}

void Gfx_SetView(const GFX_VIEW *view)
{
}

static void M_Reset(void)
{
    memset(&m_Fixture, 0, sizeof(m_Fixture));
    m_Fixture.title_event = M_NO_EVENT;
    FontRegistry_Reset(false);
    void *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "test", rom, 288768);
    Mem_Free(rom);
    CHECK_EQ_INT(m_Fixture.flush_calls, 0);
}

static bool M_Tick(const INPUT_SAMPLE raw)
{
    const size_t before = m_Fixture.arena->used;
    const int writes = m_Fixture.flush_calls;
    m_Fixture.in_tick = true;
    const bool running = g_GameDesc.tick(&raw);
    m_Fixture.in_tick = false;
    CHECK_EQ_INT(m_Fixture.arena->used, before);
    CHECK_EQ_INT(m_Fixture.flush_calls, writes + 1);
    return running;
}

static void M_Opening(void)
{
    for (int i = 0; i < 4 && m_Fixture.opening_begins == 0; i++) {
        CHECK(M_Tick((INPUT_SAMPLE) { .shot = true }));
    }
    CHECK_EQ_INT(m_Fixture.opening_begins, 1);
}

static void M_Play(void)
{
    M_Opening();
    m_Fixture.title_event = SCENE_EVENT_START;
    for (int i = 0; i < 4 && SceneTest_Top() != SCENE_GAMEPLAY; i++) {
        CHECK(M_Tick((INPUT_SAMPLE) {}));
    }
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAMEPLAY);
}

static void M_Shutdown(void)
{
    g_GameDesc.shutdown();
    CHECK_EQ_INT(m_Fixture.textures_live, 0);
    Audio_Shutdown();
}

TEST(real_program_initializes_public_gameplay_headless_and_with_audio)
{
    for (int audio = 0; audio < 2; audio++) {
        M_Reset();
        if (audio != 0) {
            CHECK(Result_Ignore(Audio_Init()));
        }
        CHECK(Result_Log(g_GameDesc.init(), LOG_LEVEL_ERROR));
        CHECK_EQ_INT(m_Fixture.textures_live, 2);
        M_Play();
        M_Shutdown();
    }
}

TEST(real_program_partial_init_cleanup_never_writes_scores)
{
    for (int failure = 1; failure <= 8; failure++) {
        M_Reset();
        CHECK(Result_Ignore(Audio_Init()));
        if (failure <= 6) {
            m_Fixture.fail_asset = failure;
        } else {
            m_Fixture.fail_texture = failure - 6;
        }
        CHECK(!Result_Ignore(g_GameDesc.init()));
        if (m_Fixture.high_scores != nullptr) {
            m_Fixture.high_scores->pending[0] = true;
        }
        CHECK_EQ_INT(m_Fixture.flush_calls, 0);
        M_Shutdown();
        CHECK_EQ_INT(m_Fixture.flush_calls, 0);
    }
}

TEST(real_program_fails_at_startup_without_a_font)
{
    M_Reset();
    FontRegistry_Reset(false);
    CHECK(!Result_Ignore(g_GameDesc.init()));
    CHECK_EQ_INT(m_Fixture.asset_step, 2);
    M_Shutdown();
}

TEST(final_quit_tick_saves_before_returning_to_the_host)
{
    for (int failure = 0; failure < 2; failure++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        M_Opening();
        m_Fixture.title_event = SCENE_EVENT_SHUTDOWN;
        m_Fixture.queue_on_quit = true;
        m_Fixture.fail_save = failure != 0;
        bool running = true;
        for (int i = 0; i < 4 && running; i++) {
            running = M_Tick((INPUT_SAMPLE) {});
        }
        CHECK(!running);
        CHECK(!m_Fixture.high_scores->pending[0]);
        CHECK_EQ_INT(m_Fixture.written, 1);
        M_Shutdown();
        CHECK_EQ_INT(m_Fixture.written, 1);
    }
}

TEST(gameover_registration_saves_before_returning_to_continue)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    M_Play();
    Score_Set(12345);
    TestSession_Edit()->stage_id = 4;
    Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAME_OVER);
    for (int i = 0; i < 1000 && SceneTest_Top() != SCENE_SCORE_ENTRY; i++) {
        CHECK(M_Tick((INPUT_SAMPLE) {}));
    }
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(m_Fixture.score_begins, 1);
    CHECK_EQ_INT(m_Fixture.score_context, HIGH_SCORES_GAMEOVER);
    CHECK_EQ_INT(m_Fixture.score_entry.score, 12345);
    CHECK_EQ_INT(m_Fixture.score_entry.stage, 5);
    CHECK_EQ_STR(m_Fixture.score_entry.route, "社");
    m_Fixture.finish_score = true;
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAME_OVER);
    CHECK(!m_Fixture.high_scores->pending[0]);
    CHECK_EQ_INT(m_Fixture.written, 1);
    CHECK_EQ_INT(m_Fixture.switch_begins, 0);
    M_Shutdown();
    CHECK_EQ_INT(m_Fixture.written, 1);
}

TEST(ending_registration_saves_before_switching_back_to_opening)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    M_Play();
    Scene_Notify(SCENE_EVENT_GAME_CLEAR);
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_ENDING);
    CHECK_EQ_INT(m_Fixture.ending_begins, 1);
    CHECK_EQ_INT(m_Fixture.ending_ticks, 1);
    m_Fixture.finish_ending = true;
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(m_Fixture.score_context, HIGH_SCORES_ENDING);
    CHECK_EQ_INT(m_Fixture.score_entry.score, 12345);
    CHECK_EQ_INT(m_Fixture.score_entry.stage, 50);
    CHECK_EQ_STR(m_Fixture.score_entry.route, "完");
    m_Fixture.finish_score = true;
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    CHECK_EQ_INT(m_Fixture.switch_begins, 1);
    CHECK(!m_Fixture.high_scores->pending[0]);
    CHECK_EQ_INT(m_Fixture.written, 1);
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(m_Fixture.ending_clears, 1);
    CHECK_EQ_INT(m_Fixture.opening_begins, 2);
    CHECK_EQ_INT(m_Fixture.written, 1);
    M_Shutdown();
}

typedef struct {
    int calls;
    SCENE scene;
} VSYNC_LOG;

static void M_OnVSync(void *const arg, void *const data)
{
    VSYNC_LOG *const log = arg;
    log->calls++;
    log->scene = SceneTest_Top();
}

TEST(vsync_hook_runs_before_each_reference_vsync_and_scene_changes)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    VSYNC_LOG log = {};
    CHECK(Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_VSYNC, M_OnVSync, &log)));
    VSYNC_CLOCK clock = {};
    int edges = 0;
    for (int i = 0; i < 30; i++) {
        edges += VSync_Advance(&clock) ? 1 : 0;
        CHECK(M_Tick((INPUT_SAMPLE) {}));
        CHECK_EQ_INT(log.calls, edges);
    }
    CHECK(edges > 0);
    CHECK_EQ_INT(log.scene, SCENE_LOGO);
    M_Opening();
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    M_Play();
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAMEPLAY);
    CHECK(g_Stage->frame == 0);
    CHECK_EQ_INT(g_Session->frame_rand, 1);
    Hook_Clear();
    M_Shutdown();
}
