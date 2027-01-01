#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/data.h"
#include "th11/game.h"
#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/replay.h"
#include "th11/saves.h"
#include "th11/scenes/replays.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/archive.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/io/file.h"
#include "core/vfs.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <string.h>

static char *m_Directory;
static bool m_Scan;
static SCENE_FLOW m_Flow;
static SCENE_EVENT_START_ARGS m_Launch;
static int32_t m_Launches;
// Holds the bytes M_WriteMetadata puts after the 8 name bytes.
static char m_NameTail[5];

static void M_WriteMetadata(
    const char *const path, const uint32_t stages, const int64_t date,
    const char *const name, const int32_t character, const int32_t partner,
    const int32_t difficulty, const int32_t last_stage)
{
    WRITER body;
    Writer_OpenBuffer(&body, &g_HeapAllocator, nullptr);
    uint8_t header[0x70] = {};
    memcpy(&header[8], m_NameTail, 4);
    Writer_WriteBytes(&body, header, sizeof(header));
    int32_t count = 0;
    for (int16_t stage = 1; stage <= 7; stage++) {
        if ((stages & (1u << stage)) == 0) {
            continue;
        }
        count++;
        uint8_t record[REPLAY_STAGE_RECORD_SIZE] = {};
        const size_t at = Writer_Tell(&body);
        Writer_WriteBytes(&body, record, sizeof(record));
        Writer_Seek(&body, at);
        Writer_WriteI16(&body, stage);
        Writer_Seek(&body, at + 0xc);
        Writer_WriteI32(&body, stage * 100);
        Writer_Seek(&body, at + 0x28);
        Writer_WriteI32(&body, stage);
        Writer_Seek(&body, at + sizeof(record));
    }
    Writer_Seek(&body, 0x58);
    Writer_WriteI32(&body, count);
    REPLAY_FILE file = {};
    file.body = Writer_TakeBuffer(&body, &file.body_size);
    CHECK(Result_Ignore(Writer_Close(&body)));
    snprintf(file.name, sizeof(file.name), "%s", name);
    file.date = date;
    file.score = 12345678;
    file.score_digit = 9;
    file.slowdown = 1.5f;
    file.character = character;
    file.partner = partner;
    file.difficulty = difficulty;
    file.last_stage = last_stage;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const bool written = Result_Ignore(Replay_Write(&writer, &file));
    if (date != INT64_MAX && character >= 0 && character < 2 && partner >= 0
        && partner < 3 && difficulty >= 0 && difficulty < 5) {
        CHECK(written);
    } else {
        // Keep the readable packed body when optional USER formatting fails.
        CHECK(!written);
    }
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    CHECK(Result_Ignore(Vfs_Write(Host_GetUserFiles(), path, data, size)));
    Allocator_Free(&g_HeapAllocator, data, size);
    Allocator_Free(&g_HeapAllocator, file.body, file.body_size);
}

static void M_WriteReplay(
    const char *const path, const uint32_t stages, const int64_t date,
    const char *const name)
{
    M_WriteMetadata(path, stages, date, name, 1, 2, 3, 8);
}

static void M_CacheSetup(void)
{
    m_Directory = TestDir_Prepare("replays");
    Th11Data_OpenFiles(m_Directory);
    FakeHost_Reset();
    Saves_Load();
}

static void M_CacheTeardown(void)
{
    Saves_Free();
    ReplayFiles_Clear();
    Th11Data_Unmount();
    Mem_Free(m_Directory);
}

static bool M_Tick(const uint32_t word)
{
    Sound_Reset();
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Gfx_BeginTick((GFX_COLOR) {});
    const bool running = Game_Tick(&sample);
    if (m_Scan) {
        Saves_ScanReplays();
    }
    Gfx_EndTick();
    return running;
}

static void M_Frames(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        CHECK(M_Tick(0));
    }
}

static void M_Press(const uint32_t word)
{
    CHECK(M_Tick(0));
    CHECK(M_Tick(word));
}

static void M_WriteAnm(void)
{
    ANM_BUILDER *const builder = Mem_Alloc(sizeof(*builder));
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *anm = nullptr;
    for (int32_t i = 0; i < 191; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(builder, 16, 16, "@");
        }
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
        const uint32_t end = 1;
        AnmBuilder_Instr(anm, script, 64, 0, 0, &end, 1);
        AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(builder, m_Directory, "title.anm");
    Mem_Free(builder);
}

static void M_Setup(void)
{
    M_CacheSetup();
    Th11Loading_WriteFiles(m_Directory);
    M_WriteAnm();
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Settings_Reset();
    Title_Reset();
    Replays_Reset();
    m_Scan = true;
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_Teardown(void)
{
    Game_Shutdown();
    GfxRecorder_Stop();
    M_CacheTeardown();
}

static void M_Open(void)
{
    Menu_Select(MENU_CURSOR_PRIMARY, 3);
    M_Press(BUTTONS_MASK_ok);
    M_Frames(32);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static RESULT M_GameplayBegin(const SCENE from)
{
    CHECK_EQ_INT(g_SceneStack->payload_size, sizeof(m_Launch));
    memcpy(&m_Launch, g_SceneStack->payload, sizeof(m_Launch));
    m_Launches++;
    return OK;
}

static CHAIN_STATUS M_GameplayUpdate(void)
{
    return CHAIN_CONTINUE;
}

// Stands in for the gameplay scene, to check how replays launch and return.
static const SCENE_STRATEGY m_Gameplay = {
    .begin = M_GameplayBegin,
    .update = M_GameplayUpdate,
    .calc_priority = 6,
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return scene == SCENE_GAMEPLAY //
        ? SceneStrategy_Begin(&m_Gameplay, from)
        : g_SceneFlow.begin_scene(scene, from);
}

TEST(cache_pending_empty_bounds_and_demo_ownership)
{
    M_CacheSetup();
    CHECK(!Saves_AreReplaysReady());
    CHECK(Saves_GetSlot(-1) == nullptr && Saves_GetSlot(75) == nullptr);
    ReplayFiles_Add("demo/demo0.rpy", Mem_Dup("demo", 4), 4);
    Saves_RequestReplayScan();
    CHECK(!Saves_AreReplaysReady());
    Saves_ScanReplays();
    CHECK(Saves_AreReplaysReady());
    for (int32_t i = 0; i < 75; i++) {
        CHECK(!Saves_GetSlot(i)->valid);
    }
    Saves_Free();
    CHECK(!Saves_AreReplaysReady());
    size_t size;
    CHECK(ReplayFiles_Find("demo/demo0.rpy", &size) != nullptr);
    M_CacheTeardown();
}

TEST(numbered_cache_keeps_bytes_and_rescan_replaces_and_removes)
{
    M_CacheSetup();
    M_WriteReplay("replay/th11_01.rpy", 6, 0, "東方地霊");
    M_WriteReplay("replay/th11_25.rpy", 128, 4102444800LL, "Last");
    CHECK(Result_Ignore(
        Vfs_Write(Host_GetUserFiles(), "replay/th11_02.rpy", "bad", 3)));
    Saves_RequestReplayScan();
    CHECK(!Saves_GetSlot(0)->valid);
    Saves_ScanReplays();
    const SAVED_REPLAY *const entry = Saves_GetSlot(0);
    CHECK(entry->valid && entry->calendar.valid);
    CHECK_EQ_STR(entry->summary.name, "東方地霊");
    char *bytes = nullptr;
    CHECK(Result_Ignore(Cp932_Encode("東方地霊", strlen("東方地霊"), &bytes)));
    CHECK_EQ_STR(entry->display_name, bytes);
    Mem_Free(bytes);
    CHECK(!Saves_GetSlot(1)->valid && Saves_GetSlot(24)->valid);
    size_t size;
    CHECK(ReplayFiles_Find(entry->path, &size) != nullptr);
    char *const removed = Str_Format("%s/replay/th11_01.rpy", m_Directory);
    CHECK(Result_Ignore(File_Remove(removed)));
    Mem_Free(removed);
    M_WriteReplay("replay/th11_25.rpy", 2, 0, "Replaced");
    Saves_RequestReplayScan();
    CHECK(ReplayFiles_Find("replay/th11_01.rpy", &size) == nullptr);
    Saves_ScanReplays();
    CHECK(!Saves_GetSlot(0)->valid);
    CHECK_EQ_STR(Saves_GetSlot(24)->summary.name, "Replaced");
    CHECK(Saves_GetSlot(24)->summary.stages[1]);
    CHECK(!Saves_GetSlot(24)->summary.stages[7]);
    M_CacheTeardown();
}

TEST(a_name_without_a_zero_runs_into_the_four_bytes_after_it)
{
    M_CacheSetup();
    strcpy(m_NameTail, "Ai");
    M_WriteReplay("replay/th11_01.rpy", 2, 0, "Kanfanil");
    strcpy(m_NameTail, "Long");
    M_WriteReplay("replay/th11_02.rpy", 2, 0, "Kanfanil");
    memset(m_NameTail, 0, sizeof(m_NameTail));
    M_WriteReplay("replay/th11_03.rpy", 2, 0, "Short");
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "KanfanilAi");
    CHECK_EQ_STR(Saves_GetSlot(1)->display_name, "KanfanilLong");
    CHECK_EQ_STR(Saves_GetSlot(2)->display_name, "Short   ");
    M_CacheTeardown();
}

TEST(user_mask_accepts_case_short_and_cp932_characters)
{
    M_CacheSetup();
    const char *const names[] = {
        "TH11_UD.RPY",
        "th11_udx.rpy",
        "th11_ud東方地霊.rpy",
        "th11_udzzz東.rpy",
        "th11_ud12345.rpy",
        "th11_ux1234.rpy",
        "ｱｲｳｴ",
    };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        char *const path = Str_Format("replay/%s", names[i]);
        M_WriteReplay(path, 2, 0, "Name");
        Mem_Free(path);
    }
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    CHECK_EQ_STR(Saves_GetSlot(25)->user_label, ".RPY");
    CHECK_EQ_STR(Saves_GetSlot(26)->user_label, "x.rp");
    char *encoded = nullptr;
    CHECK(Result_Ignore(Cp932_Encode("東方", strlen("東方"), &encoded)));
    CHECK_EQ_STR(Saves_GetSlot(28)->user_label, encoded);
    char truncated[5] = "zzz";
    truncated[3] = encoded[0];
    CHECK_EQ_STR(Saves_GetSlot(27)->user_label, truncated);
    Mem_Free(encoded);
    CHECK(!Saves_GetSlot(29)->valid);
    M_CacheTeardown();
}

TEST(user_cap_counts_corrupt_attempts)
{
    M_CacheSetup();
    for (int32_t i = 0; i < 52; i++) {
        char *const path = Str_Format("replay/th11_ud%.4d.rpy", i);
        CHECK(Result_Ignore(Vfs_Write(Host_GetUserFiles(), path, "bad", 3)));
        Mem_Free(path);
    }
    M_WriteReplay("replay/th11_ud0049.rpy", 2, 0, "Last");
    M_WriteReplay("replay/th11_ud0050.rpy", 2, 0, "TooLate");
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    CHECK(!Saves_GetSlot(25)->valid);
    CHECK_EQ_STR(Saves_GetSlot(74)->summary.name, "Last    ");
    size_t size;
    CHECK(ReplayFiles_Find("replay/th11_ud0050.rpy", &size) == nullptr);
    M_CacheTeardown();
}

TEST(title_browser_three_groups_cancel_priority_and_return)
{
    M_Setup();
    M_WriteReplay("replay/th11_01.rpy", 2, 0, "Name");
    M_Open();
    CHECK(Menu_IsShown(92) && Menu_IsShown(99));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 1);
    CHECK_EQ_INT(g_AsciiText->strings[0].pos.x, 58);
    CHECK_EQ_INT(g_AsciiText->strings[24].pos.y, 440);
    CHECK_EQ_INT(g_AsciiText->strings[0].color, 0xffffff00);
    CHECK_EQ_INT(g_AsciiText->strings[1].color, 0xff808080);
    CHECK(g_AsciiText->strings[0].shadow && !g_AsciiText->shadow);
    CHECK_EQ_INT(g_AsciiText->color, 0xffffffff);
    CHECK(
        strstr(g_AsciiText->strings[0].text, "MarisaC Lunatic All 1.5%")
        != nullptr);
    CHECK_EQ_STR(
        g_AsciiText->strings[1].text,
        "No.02 -------- --/--/-- --:-- ------- ------- --- ---%");
    M_Press(
        BUTTONS_MASK_up | BUTTONS_MASK_down | BUTTONS_MASK_left
        | BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 0);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_TERTIARY].selection, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    for (int32_t group = 1; group <= 3; group++) {
        M_Press(BUTTONS_MASK_right);
        CHECK_EQ_INT(
            g_Menu->cursors[MENU_CURSOR_TERTIARY].selection, group % 3);
        if (group < 3) {
            CHECK_EQ_STR(
                g_AsciiText->strings[0].text,
                "User  -------- --/--/-- --:-- ------- ------- --- ---%");
        }
    }
    M_Press(BUTTONS_MASK_ok | BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 5);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 11);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 1);
    M_Frames(7);
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 0);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 3);
    M_Teardown();
}

TEST(stages_exclude_gaps_slide_delay_and_restore_slot)
{
    M_Setup();
    M_WriteReplay("replay/th11_03.rpy", 12, 0, "Stages");
    M_Open();
    Menu_Select(MENU_CURSOR_PRIMARY, 2);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Menu->phase, 4);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled_count, 5);
    CHECK_EQ_INT(g_AsciiText->strings[0].pos.y, 107);
    CHECK_EQ_INT(g_AsciiText->strings[0].color, 0xffffffff);
    M_Press(BUTTONS_MASK_down | BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 4);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    M_Frames(12);
    CHECK_EQ_INT(g_AsciiText->strings[0].pos.y, 80);
    CHECK_EQ_STR(g_AsciiText->strings[1].text, "Stage 1  ---------");
    CHECK_EQ_STR(g_AsciiText->strings[2].text, "Stage 2  000003003");
    CHECK_EQ_STR(g_AsciiText->strings[3].text, "Stage 3  123456789");
    CHECK_EQ_INT(g_AsciiText->strings[2].pos.x, 220);
    CHECK_EQ_INT(g_AsciiText->strings[7].pos.y, 236);
    CHECK_EQ_INT(g_AsciiText->strings[2].color, 0xffffff00);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    M_Press(BUTTONS_MASK_cancel | BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 25);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled_count, 0);
    M_Teardown();
}

TEST(close_waits_for_host_scan)
{
    M_Setup();
    m_Scan = false;
    M_Open();
    CHECK(!Saves_AreReplaysReady());
    M_Press(BUTTONS_MASK_cancel);
    M_Frames(8);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    Saves_ScanReplays();
    CHECK(M_Tick(0));
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    M_Teardown();
}

TEST(no_selectable_stage_cannot_launch)
{
    M_Setup();
    M_WriteReplay("replay/th11_01.rpy", 0, 0, "NoStage");
    M_Open();
    M_Press(BUTTONS_MASK_ok);
    M_Frames(16);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Menu->phase, 4);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 2);
    M_Teardown();
}

static void M_CheckLaunch(const bool cold_reset)
{
    M_Setup();
    M_WriteReplay("replay/th11_udaaaa.rpy", 2, 0, "Earlier");
    M_WriteReplay("replay/th11_udtest.rpy", 128, 0, "Launch");
    // Replace only the unimplemented gameplay strategy in this test's flow.
    SceneStrategy_End(SCENE_GAMEPLAY);
    m_Flow = g_SceneFlow;
    m_Flow.begin_scene = M_BeginScene;
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    M_Frames(100);
    M_Open();
    M_Press(BUTTONS_MASK_right);
    Menu_Select(MENU_CURSOR_PRIMARY, 1);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 6);
    M_Frames(16);
    m_Launches = 0;
    M_Press(BUTTONS_MASK_ok);
    M_Frames(34);
    CHECK_EQ_INT(m_Launches, 1);
    // The launch shows the loading sprite that a stage launch from the
    // select screen shows.
    const ANM_VM *const loading = Anm_Find(g_AsciiText->loading_sprite);
    CHECK(loading != nullptr);
    CHECK_EQ_INT(loading->script_index, 16);
    CHECK_EQ_INT(m_Launch.kind, SCENE_EVENT_START_REPLAY);
    CHECK_EQ_INT(m_Launch.stage, 7);
    CHECK_EQ_INT(m_Launch.character, 1);
    CHECK_EQ_INT(m_Launch.partner, 2);
    CHECK_EQ_INT(m_Launch.difficulty, 3);
    CHECK_EQ_STR(m_Launch.replay_path, "replay/th11_udtest.rpy");
    CHECK_EQ_INT(g_MenuChoices->partner, 2);
    if (cold_reset) {
        Replays_Reset();
    }
    Scene_Notify(SCENE_EVENT_DONE);
    M_Frames(12);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(
        g_Menu->cursors[MENU_CURSOR_TERTIARY].selection, cold_reset ? 0 : 1);
    CHECK_EQ_INT(
        g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, cold_reset ? 0 : 1);
    M_Teardown();
}

TEST(fake_scene_inspects_launch_packet_and_remembered_return)
{
    M_CheckLaunch(false);
}

TEST(cold_reset_clears_remembered_slot_before_return)
{
    M_CheckLaunch(true);
}

TEST(real_embedded_demos_traverse_user_cache)
{
    M_CacheSetup();
    READER reader;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive = nullptr;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    int32_t count = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".rpy") != 0) {
            continue;
        }
        uint8_t *data = nullptr;
        CHECK(Result_Log(Archive_Read(archive, entry, &data), LOG_LEVEL_ERROR));
        char *const path = Str_Format("replay/th11_%.2d.rpy", ++count);
        CHECK(Result_Ignore(Vfs_Write(
            Host_GetUserFiles(), path, data, ArchiveEntry_GetSize(entry))));
        Mem_Free(path);
        Allocator_Free(&g_HeapAllocator, data, ArchiveEntry_GetSize(entry));
    }
    Archive_Close(archive);
    CHECK(count > 0 && count <= 25);
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    for (int32_t i = 0; i < count; i++) {
        CHECK(Saves_GetSlot(i)->valid);
        size_t size;
        CHECK(ReplayFiles_Find(Saves_GetSlot(i)->path, &size) != nullptr);
    }
    printf("    cached %d actual embedded replays\n", count);
    M_CacheTeardown();
}

TEST(unsafe_metadata_and_unrepresentable_dates_are_bounded)
{
    M_CacheSetup();
    M_WriteMetadata("replay/th11_01.rpy", 2, 0, "BadChar", 2, 0, 0, 1);
    M_WriteMetadata("replay/th11_02.rpy", 2, 0, "BadPart", 0, -1, 0, 1);
    M_WriteMetadata("replay/th11_03.rpy", 2, 0, "BadDiff", 0, 0, 5, 1);
    M_WriteMetadata("replay/th11_04.rpy", 2, 0, "BadLast", 0, 0, 0, 10);
    M_WriteReplay("replay/th11_05.rpy", 2, INT64_MAX, "BadDate");
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    for (int32_t i = 0; i < 4; i++) {
        CHECK(!Saves_GetSlot(i)->valid);
        size_t size;
        char *const path = Str_Format("replay/th11_%.2d.rpy", i + 1);
        CHECK(ReplayFiles_Find(path, &size) == nullptr);
        Mem_Free(path);
    }
    CHECK(Saves_GetSlot(4)->valid);
    CHECK(!Saves_GetSlot(4)->calendar.valid);
    M_CacheTeardown();
}

static RESULT M_FailOneRead(
    void *const context, const char *const path, READER *const reader)
{
    FAIL_IF(
        strcmp(path, "replay/th11_ud0000.rpy") == 0, "injected read failure");
    return OK;
}

TEST(user_cap_counts_failed_reads_and_later_files_still_load)
{
    M_CacheSetup();
    for (int32_t i = 0; i < 25; i++) {
        char *const path = Str_Format("replay/th11_%.2d.rpy", i + 1);
        M_WriteReplay(path, 2, 0, "FullSlot");
        Mem_Free(path);
    }
    M_WriteReplay("replay/th11_ud0000.rpy", 2, 0, "Failure");
    M_WriteReplay("replay/th11_ud0001.rpy", 2, 0, "Success");
    Vfs_SetHook(Host_GetUserFiles(), M_FailOneRead, nullptr);
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    Vfs_SetHook(Host_GetUserFiles(), nullptr, nullptr);
    for (int32_t i = 0; i < 25; i++) {
        CHECK(Saves_GetSlot(i)->valid);
    }
    CHECK(!Saves_GetSlot(25)->valid);
    CHECK(Saves_GetSlot(26)->valid);
    CHECK_EQ_STR(Saves_GetSlot(26)->user_label, "0001");
    M_CacheTeardown();
}

TEST(launch_waits_for_scan_and_invalid_dates_show_placeholders)
{
    M_Setup();
    M_WriteReplay("replay/th11_01.rpy", 2, INT64_MAX, "BadDate");
    M_Open();
    CHECK(strstr(g_AsciiText->strings[0].text, "--/--/-- --:--") != nullptr);
    M_Press(BUTTONS_MASK_ok);
    M_Frames(16);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Menu->phase, 3);
    m_Scan = false;
    Saves_RequestReplayScan();
    M_Frames(34);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Menu->phase, 3);
    Saves_ScanReplays();
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_LEAVE);
    CHECK(!M_Tick(0));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    M_Teardown();
}
