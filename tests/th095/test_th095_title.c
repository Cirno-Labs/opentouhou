#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/game_time.h"
#include "th095/loading.h"
#include "th095/menu.h"
#include "th095/scenes/title.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "stg/chain.h"

// title.anm's scripts run up to the right half of the background.
#define M_TITLE_SCRIPTS 0x68
// The VMs that the first update spawns: four of the title, the version,
// three late ones, three rows of six for the menu and the first streak.
#define M_FIRST_VMS (4 + 1 + 3 + 3 * 6 + 1)
// The logo and subtitle, the version and the late sprites, without the
// first streak.
#define M_AFTER_SCENE_VMS (2 + 1 + 3)
#define M_LOADING_SPRITES 3
#define M_STREAK_INTERVAL 5

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;
static ANM_VM *m_Loading[M_LOADING_SPRITES];
static int32_t m_Starts;
static int32_t m_InterruptsAtStart;

// Writes an ANM file of one sprite whose scripts show it and stop.
static void M_WriteAnm(const char *const name, const int32_t scripts)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 0; i < scripts; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t args[1] = { 0 };
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Returns the VMs of layer 0, putting the first count of them in out.
static int32_t M_Sprites(ANM_VM **const out, const int32_t count)
{
    Anm_Update();
    int32_t n = 0;
    for (ANM_VM *vm = Anm_GetLayer(0); vm != nullptr; vm = vm->next_in_layer) {
        if (n < count) {
            out[n] = vm;
        }
        n++;
    }
    return n;
}

// Counts the loading sprites that hold interrupt 1.
static int32_t M_FadingSprites(void)
{
    int32_t fading = 0;
    for (int32_t i = 0; i < M_LOADING_SPRITES; i++) {
        fading += m_Loading[i]->pending_interrupt == 1;
    }
    return fading;
}

static void M_OnStart(void *const arg, void *const data)
{
    m_Starts++;
    m_InterruptsAtStart = M_FadingSprites();
}

// Writes the files that the loading screen and the title load, without
// title.anm unless with_title, and shows the loading screen.
static void M_Setup(const char *const case_name, const bool with_title)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteAnm("nowloading.anm", M_LOADING_SPRITES);
    M_WriteAnm("text.anm", 1);
    M_WriteAnm("ascii.anm", 1);
    M_WriteAnm("capture.anm", 1);
    M_WriteAnm("title_v.anm", 1);
    if (with_title) {
        M_WriteAnm("title.anm", M_TITLE_SCRIPTS);
    }
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Loading_Register(), LOG_LEVEL_ERROR));
    ASSERT(M_Sprites(m_Loading, M_LOADING_SPRITES) == M_LOADING_SPRITES);
    m_Starts = 0;
    m_InterruptsAtStart = -1;
    CHECK(Result_Log(
        Hook_Subscribe(TITLE_EVENT_START, M_OnStart, nullptr),
        LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Hook_Clear();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(begin_fades_the_loading_sprites_out_then_raises_the_start)
{
    M_Setup("start", true);
    CHECK_EQ_INT(M_FadingSprites(), 0);
    CHECK(Result_Log(g_SceneTitle.begin(SCENE_NONE), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(m_InterruptsAtStart, M_LOADING_SPRITES);
    M_Teardown();
}

TEST(begin_without_title_anm_fails_and_keeps_the_loading_sprites)
{
    M_Setup("missing", false);
    CHECK(!Result_Ignore(g_SceneTitle.begin(SCENE_NONE)));
    CHECK_EQ_INT(m_Starts, 0);
    CHECK_EQ_INT(M_FadingSprites(), 0);
    M_Teardown();
}

TEST(the_first_update_spawns_the_title_and_a_streak_follows_every_fifth)
{
    M_Setup("update", true);
    CHECK(Result_Log(g_SceneTitle.begin(SCENE_NONE), LOG_LEVEL_ERROR));
    ANM_VM *sprites[1];
    CHECK_EQ_INT(M_Sprites(sprites, 0), M_LOADING_SPRITES);
    CHECK_EQ_INT(g_SceneTitle.update(), CHAIN_CONTINUE);
    const int32_t first = M_Sprites(sprites, 0);
    CHECK_EQ_INT(first, M_LOADING_SPRITES + M_FIRST_VMS);
    for (int32_t i = 1; i < M_STREAK_INTERVAL; i++) {
        g_SceneTitle.update();
    }
    CHECK_EQ_INT(M_Sprites(sprites, 0), first);
    g_SceneTitle.update();
    CHECK_EQ_INT(M_Sprites(sprites, 0), first + 1);
    M_Teardown();
}

TEST(after_a_scene_the_second_update_skips_the_background_for_the_select)
{
    M_Setup("after_scene", true);
    CHECK(Result_Log(g_SceneTitle.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    ANM_VM *sprites[1];
    // The first update waits for the load.
    CHECK_EQ_INT(g_SceneTitle.update(), CHAIN_CONTINUE);
    CHECK_EQ_INT(M_Sprites(sprites, 0), M_LOADING_SPRITES);
    CHECK_EQ_INT(g_SceneTitle.update(), CHAIN_CONTINUE);
    CHECK_EQ_INT(M_Sprites(sprites, 0), M_LOADING_SPRITES + M_AFTER_SCENE_VMS);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_SELECT);
    M_Teardown();
}
