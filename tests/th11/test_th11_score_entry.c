#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/frame_timing.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/player/movement.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/scenes/scores.h"
#include "th11/scenes/title.h"
#include "th11/session.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/text/font_registry.h"
#include "core/vfs.h"
#include "stg/replay_files.h"

#include <math.h>
#include <string.h>

static char *m_Directory;
static bool m_InTick;
static int32_t m_DateReads;
static int64_t m_Date;
static uint32_t m_Flags;
static uint32_t m_InputFlags;
static uint8_t m_Config[REPLAY_CONFIG_SIZE];
static PLAYER_MOVEMENT m_Movement;
static ANM_VM m_Primary;
static const SHOT_TYPE m_Shot = {
    .power_levels = 4,
    .power_unit = 100,
    .speed = 4,
    .speed_focused = 2,
};

static void M_UnexpectedContinue(void)
{
    CHECK(false);
}

static const REPLAY_GAME m_Game = {
    .flags = &m_Flags,
    .config = m_Config,
    .input_flags = &m_InputFlags,
    .continue_menu = M_UnexpectedContinue,
};

static int64_t M_GetDate(void)
{
    CHECK(!m_InTick);
    m_DateReads++;
    return m_Date;
}

static void M_ClearFlags(const uint32_t mask)
{
    m_Flags &= ~mask;
}

static const FRAME_TIMING_GAME m_Timing = {
    .flags = &m_Flags,
    .clear_flags = M_ClearFlags,
};

static bool M_Tick(const uint32_t word)
{
    Sound_Reset();
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Scores_UpdateDates();
    Saves_ScanReplays();
    Gfx_BeginTick((GFX_COLOR) {});
    m_InTick = true;
    const bool running = Game_Tick(&sample);
    m_InTick = false;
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

static ANM_VM *M_Find(const int32_t slot, const int32_t script)
{
    for (ANM_VM *vm = Anm_GetLayer(22); vm != nullptr; vm = vm->next_in_layer) {
        if (vm->script_file == slot && vm->script_index == script
            && !vm->removing) {
            return vm;
        }
    }
    return nullptr;
}

static const ASCII_STRING *M_Text(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        if (strcmp(g_AsciiText->strings[i].text, text) == 0) {
            return &g_AsciiText->strings[i];
        }
    }
    return nullptr;
}

static void M_ExpectName(const char *const name)
{
    const ASCII_STRING *const text = M_Text(name);
    CHECK(text != nullptr);
    if (text != nullptr) {
        CHECK_EQ_INT(
            text->pos.x, g_Menu->screen == MENU_SCREEN_NAME_ENTRY ? 84 : 112);
        CHECK_EQ_INT(text->color, 0xffffffff);
        CHECK_EQ_INT(text->font, ASCII_FONT_NORMAL);
        CHECK_EQ_INT(text->shadow, g_Menu->screen == MENU_SCREEN_NAME_ENTRY);
    }
}

static void M_WriteTitle(void)
{
    ANM_BUILDER *const builder = Mem_Alloc(sizeof(*builder));
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *anm = nullptr;
    for (int32_t i = 0; i < 180; i++) {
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

static void M_Init(void)
{
    FakeHost_Reset();
    FakeHost_Edit()->get_date = M_GetDate;
    m_DateReads = 0;
    m_Date = INT64_C(1700000000);
    m_InTick = false;
    m_Flags = 0;
    m_InputFlags = 0;
    memset(m_Config, 0, sizeof(m_Config));
    memset(&m_Movement, 0, sizeof(m_Movement));
    memset(&m_Primary, 0, sizeof(m_Primary));
    TestFonts_UseBuiltin();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    Saves_Load();
    Settings_Reset();
    Title_Reset();
    Scores_Reset();
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_Setup(void)
{
    m_Directory = TestDir_Prepare("score-entry");
    Th11Loading_WriteFiles(m_Directory);
    M_WriteTitle();
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    M_Init();
}

static void M_Teardown(void)
{
    Player_DestroyMovement(&m_Movement);
    Game_Shutdown();
    Saves_Free();
    Anm_ShutdownText();
    FontRegistry_Reset(false);
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
    FakeHost_Edit()->get_date = g_NullHost.get_date;
}

static void M_Run(const int32_t score, const int32_t continues)
{
    SESSION session = *g_Session;
    session.run.stage = STAGE_6;
    session.run.initial_stage = STAGE_1;
    session.run.practice = true;
    session.score.value = score;
    session.player.continues = continues;
    session.player.lives = 3;
    Session_Restore(&session);
}

static void M_Record(void)
{
    Player_DestroyMovement(&m_Movement);
    Anm_StartScript(&m_Primary, ASCII_SLOT, 16);
    CHECK(
        Result_Ignore(Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary)));
    CHECK(
        Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr, &m_Game, true)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, true)));
    Replay_SetPaused(false);
    M_Frames(1);
    Replay_StopRecording();
    CHECK(Result_Ignore(Replay_SetGame(nullptr)));
}

static void M_OpenEntry(void)
{
    Menu_Push(MENU_CURSOR_PRIMARY);
    Menu_SetScreen(MENU_SCREEN_NAME_ENTRY);
    Scene_Notify(SCENE_EVENT_ENTER_NAME);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_SceneStack->depth, 2);
}

static void M_ReadyEntry(void)
{
    M_OpenEntry();
    M_Frames(9);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_EndEntry(void)
{
    Menu_Select(MENU_CURSOR_REPLAY, 90);
    M_Press(BUTTONS_MASK_confirm);
    CHECK_EQ_INT(g_Menu->phase, 3);
    M_Frames(6);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(M_Tick(0));
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAY_SAVE);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
}

static void M_ReadySave(void)
{
    M_EndEntry();
    CHECK(M_Tick(0));
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    M_Frames(9);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_EnterSaveName(const int32_t slot)
{
    Menu_Select(MENU_CURSOR_PRIMARY, slot);
    M_Press(BUTTONS_MASK_confirm);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
}

static REPLAY_FILE *M_ReadReplay(const char *const path)
{
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(path, &size);
    CHECK(data != nullptr);
    if (data == nullptr) {
        return nullptr;
    }
    READER reader;
    Reader_OpenBuffer(&reader, data, size, path);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(Replay_Load(&reader, &file)));
    Reader_Close(&reader);
    return file;
}

static uint8_t *M_Serialize(
    const char *const name, const REPLAY_CALENDAR *const calendar,
    size_t *const size)
{
    const REPLAY_SAVE_INFO info = { .name = name, .calendar = calendar };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Ignore(Replay_Save(&writer, &info)));
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

TEST(entry_inserts_blank_score_and_preserves_native_first_frame_and_counters)
{
    M_Setup();
    M_Run(2000000, 0x123);
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Reset();
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_Timing)));
    FrameTiming_Update(31);
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(0);
    const float progress =
        (float)(g_FrameTiming->elapsed / g_FrameTiming->limit);
    const float slow = (float)(100.0 - progress * 100.0);
    Scores_UpdateDates();
    const int64_t cached_date = m_Date;
    m_Date += 3600;
    m_InTick = true;
    M_OpenEntry();
    m_InTick = false;
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 30);
    CHECK_EQ_INT(g_Session->run.stage, 0);
    CHECK_EQ_INT(g_Session->run.initial_stage, 0);
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->player.continues, 0x123);
    CHECK(g_Session->run.practice);
    const HIGH_SCORE *const entry =
        &Progress_GetRecord(0, 0)->high_scores[1][0];
    CHECK_EQ_INT(entry->score, 2000000);
    CHECK_EQ_INT(entry->stage, 8);
    CHECK_EQ_INT(entry->continues, 0x23);
    CHECK_EQ_INT(entry->date, cached_date);
    CHECK_EQ_STR((const char *)entry->name, "        ");
    CHECK(memcmp(&entry->slowdown, &slow, sizeof(slow)) == 0);
    CHECK(g_Progress->settings.bgm_heard[17]);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/th10_17.wav");
    M_Frames(6);
    CHECK_EQ_INT(g_Menu->timer.current, 6);
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK(M_Tick(BUTTONS_MASK_confirm));
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    M_ExpectName("        ");
    CHECK_EQ_INT(g_AsciiText->strings[0].color, 0xffffffff);
    CHECK_EQ_INT(g_AsciiText->strings[1].color, 0xff404040);
    CHECK_EQ_INT(g_AsciiText->strings[9].pos.y, 322);
    CHECK_EQ_INT(Progress_GetRecord(0, 1)->high_scores[1][0].score, 1000000);
    CHECK(!g_AsciiText->shadow);
    CHECK_EQ_INT(g_AsciiText->color, 0xffffffff);
    M_Teardown();
}

TEST(grid_wraps_rows_and_whole_grid_and_empty_back_skips_cancel_and_sounds)
{
    M_Setup();
    M_Run(2000000, 0);
    M_ReadyEntry();
    M_Press(BUTTONS_MASK_up);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 78);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 12);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 0);
    M_Press(BUTTONS_MASK_left);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 12);
    M_Press(BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 0);
    Menu_Select(MENU_CURSOR_REPLAY, 90);
    M_Press(BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 78);
    Menu_Select(MENU_CURSOR_REPLAY, 89);
    M_Press(BUTTONS_MASK_confirm | BUTTONS_MASK_menu);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_ExpectName("        ");
    M_Press(BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Teardown();
}

TEST(eight_bytes_overwrite_back_space_and_end_cancel_commit_before_erase)
{
    M_Setup();
    M_Run(2000000, 0);
    M_ReadyEntry();
    for (int32_t i = 0; i < 8; i++) {
        Menu_Select(MENU_CURSOR_REPLAY, i);
        M_Press(BUTTONS_MASK_shoot);
    }
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 90);
    M_ExpectName("ABCDEFGH");
    CHECK_EQ_INT(M_Text("_")->pos.x, 147);
    Menu_Select(MENU_CURSOR_REPLAY, 25);
    M_Press(BUTTONS_MASK_confirm);
    M_ExpectName("ABCDEFGZ");
    Menu_Select(MENU_CURSOR_REPLAY, 89);
    M_Press(BUTTONS_MASK_confirm);
    M_ExpectName("ABCDEFG ");
    Menu_Select(MENU_CURSOR_REPLAY, 88);
    M_Press(BUTTONS_MASK_confirm);
    M_ExpectName("ABCDEFG ");
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 90);
    M_Press(BUTTONS_MASK_confirm | BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 10);
    CHECK_EQ_INT(g_SoundEvents->queue[1], 11);
    CHECK_EQ_STR(
        (const char *)Progress_GetRecord(0, 0)->high_scores[1][0].name,
        "ABCDEFG ");
    CHECK_EQ_STR((const char *)g_Progress->settings.last_name, "ABCDEFG ");
    CHECK(Result_Ignore(Saves_Write()));
    Saves_Load();
    Progress_Load();
    CHECK_EQ_STR(
        (const char *)Progress_GetRecord(0, 0)->high_scores[1][0].name,
        "ABCDEFG ");
    M_Teardown();
}

TEST(nonqualifying_score_has_no_grid_and_cancel_uses_confirm_sound)
{
    M_Setup();
    M_Run(-1, 0);
    M_OpenEntry();
    CHECK_EQ_INT(g_Menu->timer.current, -1);
    M_Frames(8);
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_AsciiText->string_count, 11);
    CHECK_EQ_INT(g_AsciiText->strings[0].color, 0xffffffff);
    CHECK_EQ_INT(g_AsciiText->strings[9].color, 0xff6f6fff);
    M_Press(BUTTONS_MASK_menu);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 10);
    CHECK_EQ_INT(Progress_GetRecord(0, 0)->high_scores[1][9].score, 100000);
    M_Teardown();
}

TEST(title_handoff_keeps_shared_animations_and_replay_open_waits_for_scan)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    M_ReadyEntry();
    ANM_VM *const frame = M_Find(MENU_ANM_SLOT, 92);
    ANM_VM *const footer = M_Find(ASCII_SLOT, 18);
    CHECK(frame != nullptr && footer != nullptr);
    const ANM_ID frame_id = frame != nullptr ? frame->id : 0;
    const ANM_ID footer_id = footer != nullptr ? footer->id : 0;
    M_EndEntry();
    CHECK(Anm_Find(frame_id) != nullptr);
    CHECK(Anm_Find(footer_id) != nullptr);
    CHECK(M_Tick(0));
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 25);
    CHECK_EQ_INT(g_Session->run.stage, 8);
    CHECK_EQ_INT(g_Session->run.initial_stage, 8);
    CHECK(!Saves_AreReplaysReady());
    CHECK(Anm_Find(frame_id) != nullptr);
    CHECK(Anm_Find(footer_id) != nullptr);
    CHECK(M_Find(MENU_ANM_SLOT, 102) == nullptr);
    CHECK(M_Find(MENU_ANM_SLOT, 103) != nullptr);
    Saves_RequestReplayScan();
    for (int32_t i = 0; i < 10; i++) {
        Menu_BeginCalc();
        CHECK_EQ_INT(g_SceneReplaySave.update(), CHAIN_CONTINUE);
    }
    CHECK_EQ_INT(g_Menu->phase, 1);
    Saves_ScanReplays();
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_Menu->phase, 2);
    M_Press(BUTTONS_MASK_up);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 24);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 0);
    M_Press(BUTTONS_MASK_menu);
    CHECK_EQ_INT(g_Menu->phase, 4);
    M_Frames(6);
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK(M_Tick(0));
    CHECK(!Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK(!g_Replay->active);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/th11_00.wav");
    M_Frames(1);
    CHECK(Anm_Find(frame_id) == nullptr);
    CHECK(Anm_Find(footer_id) == nullptr);
    M_Teardown();
}

TEST(replay_editor_accepts_input_immediately_but_draws_name_after_ten_frames)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    M_ReadyEntry();
    M_ReadySave();
    M_EnterSaveName(24);
    CHECK(M_Text("        ") == nullptr);
    const ASCII_STRING *const row = &g_AsciiText->strings[0];
    CHECK_EQ_INT(row->pos.x, 58);
    CHECK_EQ_INT(row->pos.y, 440);
    CHECK(!row->shadow);
    CHECK(M_Tick(BUTTONS_MASK_shoot));
    CHECK_EQ_INT(g_SoundEvents->queue[0], 10);
    M_Frames(9);
    M_ExpectName("A       ");
    CHECK_EQ_INT(M_Text("_")->pos.x, 121);
    const ASCII_STRING *const space = M_Text("\201");
    const ASCII_STRING *const back = M_Text("\177");
    const ASCII_STRING *const end = M_Text("\200");
    CHECK(space != nullptr && back != nullptr && end != nullptr);
    if (space != nullptr && end != nullptr) {
        CHECK_EQ_INT(space->pos.x, 392);
        CHECK_EQ_INT(end->pos.x, 428);
        CHECK_EQ_INT(end->pos.y, 456);
    }
    M_Press(BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Menu->phase, 3);
    M_ExpectName("        ");
    M_Press(BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    CHECK_EQ_INT(g_AsciiText->strings[24].pos.y, 440);
    CHECK(g_AsciiText->strings[24].shadow);
    M_Teardown();
}

TEST(real_replay_save_overwrite_and_reenter_preserve_captured_choices_and_dates)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    CHECK_EQ_INT(g_Replay->character, 0);
    Session_SetCharacter(1);
    Session_SetPartner(2);
    Session_SetDifficulty(4);
    M_ReadyEntry();
    M_ReadySave();
    M_EnterSaveName(24);
    const int64_t prepared_date = g_Replay->date;
    m_Date += 86400;
    REPLAY_CALENDAR calendar;
    Replay_GetCalendar(prepared_date, &calendar);
    Menu_Select(MENU_CURSOR_REPLAY, 1);
    M_Press(BUTTONS_MASK_shoot);
    Menu_Select(MENU_CURSOR_REPLAY, 90);
    M_Press(BUTTONS_MASK_confirm | BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 44);
    CHECK_EQ_INT(g_SoundEvents->queue[1], 10);
    CHECK_EQ_INT(g_SoundEvents->queue[2], 11);
    const SAVED_REPLAY *const saved = Saves_GetSlot(24);
    CHECK(saved->valid);
    CHECK_EQ_STR(saved->path, "replay/th11_25.rpy");
    CHECK_EQ_STR(saved->display_name, "B       ");
    CHECK_EQ_INT(saved->summary.character, 0);
    CHECK_EQ_INT(saved->summary.partner, 0);
    CHECK_EQ_INT(saved->summary.difficulty, 1);
    CHECK_EQ_INT(saved->summary.last_stage, 8);
    CHECK_EQ_INT(saved->summary.date, prepared_date);
    CHECK(saved->summary.stages[6]);
    CHECK(memcmp(&calendar, &saved->calendar, sizeof(calendar)) == 0);
    CHECK(!Vfs_Exists(Host_GetUserFiles(), saved->path));
    CHECK(Result_Ignore(Saves_Write()));
    CHECK(Vfs_Exists(Host_GetUserFiles(), saved->path));
    CHECK(Vfs_Exists(Host_GetUserFiles(), "scoreth11.dat"));
    REPLAY_FILE *const file = M_ReadReplay(saved->path);
    CHECK(file != nullptr);
    if (file != nullptr) {
        CHECK_EQ_STR(file->name, "B       ");
        CHECK_EQ_INT(file->character, 0);
        CHECK_EQ_INT(file->stages[6].input_count, 1);
        Replay_Free(file);
    }
    m_Date += 86400;
    M_EnterSaveName(24);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 90);
    M_Press(BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Menu->phase, 3);
    Menu_Select(MENU_CURSOR_REPLAY, 2);
    M_Press(BUTTONS_MASK_shoot);
    Menu_Select(MENU_CURSOR_REPLAY, 90);
    M_Press(BUTTONS_MASK_confirm);
    CHECK_EQ_STR(Saves_GetSlot(24)->display_name, "C       ");
    CHECK_EQ_INT(Saves_GetSlot(24)->summary.date, m_Date);
    CHECK(Result_Ignore(Saves_Write()));
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    CHECK_EQ_STR(Saves_GetSlot(24)->display_name, "C       ");
    CHECK_EQ_INT(Saves_GetSlot(24)->summary.character, 0);
    CHECK(m_DateReads > 0);
    M_Teardown();
}

TEST(
    forced_entry_teardown_keeps_inserted_blank_and_gap_restart_drops_old_footer)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    M_ReadyEntry();
    Menu_Select(MENU_CURSOR_REPLAY, 0);
    M_Press(BUTTONS_MASK_shoot);
    M_ExpectName("A       ");
    Player_DestroyMovement(&m_Movement);
    Game_Shutdown();
    CHECK_EQ_STR(
        (const char *)Progress_GetRecord(0, 0)->high_scores[1][0].name,
        "        ");
    CHECK_EQ_STR((const char *)g_Progress->settings.last_name, "        ");
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    M_Run(3000000, 0);
    M_Record();
    M_ReadyEntry();
    M_EndEntry();
    CHECK(!Scene_IsOpen(SCENE_REPLAY_SAVE));
    Player_DestroyMovement(&m_Movement);
    Game_Shutdown();
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    M_Run(4000000, 0);
    M_Record();
    M_ReadyEntry();
    CHECK(M_Find(ASCII_SLOT, 18) != nullptr);
    M_ReadySave();
    CHECK(M_Find(ASCII_SLOT, 18) != nullptr);
    M_Teardown();
}

TEST(
    cached_calendar_preserves_all_codec_bytes_and_invalid_date_consumes_first_save)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    Replay_PrepareSave(m_Date, 1);
    REPLAY_CALENDAR date;
    Replay_GetCalendar(m_Date, &date);
    size_t cached_size;
    uint8_t *const cached = M_Serialize("Wire    ", &date, &cached_size);
    size_t fallback_size;
    uint8_t *const fallback = M_Serialize("Wire    ", nullptr, &fallback_size);
    CHECK_EQ_INT(cached_size, fallback_size);
    if (cached_size == fallback_size) {
        CHECK(memcmp(cached, fallback, cached_size) == 0);
    }
    Allocator_Free(&g_HeapAllocator, cached, cached_size);
    Allocator_Free(&g_HeapAllocator, fallback, fallback_size);
    Replay_Discard();
    Session_SetStage(STAGE_6);
    M_Record();
    Replay_PrepareSave(INT64_MAX, 1);
    Replay_GetCalendar(INT64_MAX, &date);
    CHECK(!date.valid);
    const REPLAY_SAVE_INFO info = { .name = "failure", .calendar = &date };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(!Result_Ignore(Replay_Save(&writer, &info)));
    CHECK(g_Replay->saved);
    CHECK(isnan(g_Replay->slowdown));
    Result_Ignore(Writer_Close(&writer));
    M_Teardown();
}

TEST(all_numbered_slots_cache_real_bytes_and_overflow_preserves_accepted_writes)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    Replay_PrepareSave(m_Date, 1);
    REPLAY_CALENDAR date;
    Replay_GetCalendar(m_Date, &date);
    size_t size;
    uint8_t *const data = M_Serialize("Slots   ", &date, &size);
    for (int32_t slot = 0; slot < SAVED_REPLAY_NUMBERED_COUNT; slot++) {
        CHECK(Result_Ignore(
            Saves_PutReplayFile(slot, Mem_Dup(data, size), size, &date)));
        const SAVED_REPLAY *const entry = Saves_GetSlot(slot);
        CHECK(entry->valid);
        CHECK_EQ_STR(entry->display_name, "Slots   ");
        size_t cached_size = 0;
        const uint8_t *const cached =
            ReplayFiles_Find(entry->path, &cached_size);
        CHECK_EQ_INT(cached_size, size);
        CHECK(cached != nullptr && cached != data);
        if (cached != nullptr && cached_size == size) {
            CHECK(memcmp(cached, data, size) == 0);
        }
        CHECK(Result_Ignore(Saves_Write()));
    }
    CHECK(!Result_Ignore(
        Saves_PutReplayFile(-1, Mem_Dup(data, size), size, &date)));
    CHECK(!Result_Ignore(
        Saves_PutReplayFile(25, Mem_Dup(data, size), size, &date)));
    CHECK(Result_Ignore(
        Saves_PutReplayFile(0, Mem_Dup(data, size), size, &date)));
    CHECK(Result_Ignore(
        Saves_PutReplayFile(1, Mem_Dup(data, size), size, &date)));
    size_t replacement_size;
    uint8_t *const replacement =
        M_Serialize("Replace ", &date, &replacement_size);
    CHECK(!Result_Ignore(Saves_PutReplayFile(
        2, Mem_Dup(replacement, replacement_size), replacement_size, &date)));
    CHECK_EQ_STR(Saves_GetSlot(2)->display_name, "Slots   ");
    CHECK(Result_Ignore(Saves_PutReplayFile(
        0, Mem_Dup(replacement, replacement_size), replacement_size, &date)));
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "Replace ");
    CHECK(Result_Ignore(Saves_Write()));
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "Replace ");
    CHECK_EQ_STR(Saves_GetSlot(1)->display_name, "Slots   ");
    CHECK_EQ_STR(Saves_GetSlot(24)->display_name, "Slots   ");
    CHECK(!Saves_GetSlot(25)->valid);
    Allocator_Free(&g_HeapAllocator, data, size);
    Allocator_Free(&g_HeapAllocator, replacement, replacement_size);
    M_Teardown();
}

TEST(replay_write_failure_is_dropped_while_the_in_memory_save_remains)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    Replay_PrepareSave(m_Date, 1);
    REPLAY_CALENDAR date;
    Replay_GetCalendar(m_Date, &date);
    size_t size;
    uint8_t *const data = M_Serialize("Retained", &date, &size);
    CHECK(Result_Ignore(Saves_PutReplayFile(0, data, size, &date)));
    CHECK(Result_Ignore(NullHost_OpenFiles(m_Directory, nullptr)));
    CHECK(!Result_Ignore(Saves_Write()));
    CHECK(Result_Ignore(NullHost_OpenFiles(m_Directory, m_Directory)));
    CHECK(Result_Ignore(Saves_Write()));
    CHECK(!Vfs_Exists(Host_GetUserFiles(), "replay/th11_01.rpy"));
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "Retained");
    REPLAY_FILE *const file = M_ReadReplay("replay/th11_01.rpy");
    CHECK(file != nullptr);
    Replay_Free(file);
    M_Teardown();
}

TEST(original_title_and_ascii_assets_draw_score_grid_and_replay_editor)
{
    READER archive;
    CHECK(Result_Ignore(Th11Data_OpenRetailArchive(&archive)));
    Reader_Close(&archive);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_MountRetail()));
    m_Directory = nullptr;
    FakeHost_Reset();
    FakeHost_Edit()->get_date = M_GetDate;
    m_Date = INT64_C(1700000000);
    m_InTick = false;
    m_Flags = 0;
    m_InputFlags = 0;
    memset(&m_Movement, 0, sizeof(m_Movement));
    TestFonts_UseBuiltin();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    Settings_Reset();
    Title_Reset();
    Scores_Reset();
    Saves_Load();
    Chain_Init();
    Session_Reset();
    FrameTiming_Reset();
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Ignore(Render_Register()));
    Progress_Reset();
    Progress_Load();
    const BUTTONS_SAMPLE empty = {};
    Buttons_Latch(&empty);
    Buttons_Update();
    Buttons_Update();
    CHECK(Result_Ignore(Ascii_Register()));
    Ascii_Activate();
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_ENDING)));
    CHECK(Anm_GetFile(MENU_ANM_SLOT) != nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) != nullptr);
    M_Run(2000000, 0);
    Anm_StartScript(&m_Primary, ASCII_SLOT, 16);
    CHECK(
        Result_Ignore(Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary)));
    CHECK(
        Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr, &m_Game, true)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, true)));
    Replay_SetPaused(false);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Replay_StopRecording();
    CHECK(Result_Ignore(Replay_SetGame(nullptr)));
    Scores_UpdateDates();
    Menu_SetScreen(MENU_SCREEN_NAME_ENTRY);
    CHECK(Result_Ignore(g_SceneScoreEntry.begin(SCENE_TITLE)));
    Menu_SetPhase(2);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Gfx_BeginTick((GFX_COLOR) {});
    g_SceneScoreEntry.draw();
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK(GfxRecorder_QuadCount() > 100);
    M_ExpectName("        ");
    CHECK(M_Text("\201") != nullptr);
    g_SceneScoreEntry.end(SCENE_TITLE);
    Menu_SetScreen(MENU_SCREEN_REPLAY_SAVE);
    CHECK(Result_Ignore(g_SceneReplaySave.begin(SCENE_TITLE)));
    Saves_ScanReplays();
    Menu_SetPhase(2);
    Menu_Select(MENU_CURSOR_PRIMARY, 12);
    const BUTTONS_SAMPLE confirm = Buttons_DecodeWord(BUTTONS_MASK_confirm);
    Buttons_Latch(&confirm);
    Buttons_Update();
    Menu_BeginCalc();
    CHECK_EQ_INT(g_SceneReplaySave.update(), CHAIN_CONTINUE);
    CHECK_EQ_INT(g_Menu->phase, 3);
    Menu_SetTimer(10);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Gfx_BeginTick((GFX_COLOR) {});
    g_SceneReplaySave.draw();
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK(GfxRecorder_QuadCount() > 100);
    M_ExpectName("        ");
    CHECK(M_Text("\200") != nullptr);
    g_SceneReplaySave.end(SCENE_TITLE);
    g_SceneTitle.end(SCENE_NONE);
    M_Teardown();
}

TEST(initial_cp932_bytes_trim_spaces_without_trimming_multibyte_glyphs)
{
    M_Setup();
    M_Run(2000000, 0);
    const LAST_NAME name = { { 0x82, 0xa0, 'X', ' ', ' ', ' ', ' ', ' ', 0 } };
    Progress_SetLastName(&name);
    M_ReadyEntry();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_REPLAY].selection, 90);
    M_ExpectName((const char *)name.name);
    const ASCII_STRING *const cursor = M_Text("_");
    CHECK(cursor != nullptr);
    if (cursor != nullptr) {
        CHECK_EQ_INT(cursor->pos.x, 111);
    }
    M_Press(BUTTONS_MASK_confirm | BUTTONS_MASK_menu);
    CHECK(
        memcmp(g_Progress->settings.last_name, name.name, sizeof(name.name))
        == 0);
    CHECK(
        memcmp(
            Progress_GetRecord(0, 0)->high_scores[1][0].name, name.name,
            sizeof(name.name))
        == 0);
    M_Teardown();
}

TEST(replay_empty_back_confirm_skips_cancel_but_end_empty_cancel_returns_slots)
{
    M_Setup();
    M_Run(2000000, 0);
    M_Record();
    M_ReadyEntry();
    M_ReadySave();
    M_EnterSaveName(0);
    Menu_Select(MENU_CURSOR_REPLAY, 89);
    M_Press(BUTTONS_MASK_confirm | BUTTONS_MASK_menu);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    Menu_Select(MENU_CURSOR_REPLAY, 90);
    M_Press(BUTTONS_MASK_confirm | BUTTONS_MASK_menu);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 44);
    CHECK_EQ_INT(g_SoundEvents->queue[1], 10);
    CHECK_EQ_INT(g_SoundEvents->queue[2], -1);
    CHECK(Saves_GetSlot(0)->valid);
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "        ");
    M_Teardown();
}
