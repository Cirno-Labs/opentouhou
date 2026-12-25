#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/data.h"
#include "th10/gui/state.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/saves.h"
#include "th10/scene.h"
#include "th10/scenes/ending.h"
#include "th10/scenes/scores.h"
#include "th10/session.h"

#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_ENTRY_START 0
// The calcs that the select takes from the last press to the stage.
#define M_LAUNCH_TICKS 120
// The ANM slot that the ending's slot 0 is.
#define M_FIRST_SLOT 29
// The slot of text.anm, and the script of the ending's first line in it.
#define M_TEXT_SLOT 0
#define M_FIRST_LINE_SCRIPT 0x42
// title.anm's frame of the menus, with the logo at the bottom left.
#define M_TITLE_FRAME_SCRIPT 91

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static uint8_t m_Bytes[1024];
static size_t m_Size;

// Starts a file of one script, at offset 12.
static void M_Begin(void)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    const int32_t header[3] = { 1, 12, 0x100 };
    memcpy(m_Bytes, header, sizeof(header));
    m_Size = sizeof(header);
}

static void M_Add(
    const uint16_t time, const uint8_t opcode, const void *const args,
    const uint8_t size)
{
    memcpy(&m_Bytes[m_Size], &time, sizeof(time));
    m_Bytes[m_Size + 2] = opcode;
    m_Bytes[m_Size + 3] = size;
    memcpy(&m_Bytes[m_Size + 4], args, size);
    m_Size += 4 + (size_t)size;
}

static void M_AddInts(
    const uint16_t time, const uint8_t opcode, const int32_t a, const int32_t b,
    const int32_t c, const int32_t count)
{
    const int32_t args[3] = { a, b, c };
    M_Add(time, opcode, args, (uint8_t)(count * sizeof(int32_t)));
}

// Adds a line, stored with the dialogue's xor key.
static void M_AddLine(const uint16_t time, const char *const text)
{
    uint8_t args[64] = {};
    const size_t size = strlen(text) + 1;
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (size_t i = 0; i < size; i++) {
        args[i] = (uint8_t)text[i] ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    M_Add(time, ENDING_OP_TEXT, args, (uint8_t)size);
}

static void M_AddPath(
    const uint16_t time, const uint8_t opcode, const char *const path)
{
    M_Add(time, opcode, path, (uint8_t)(strlen(path) + 1));
}

// Adds a load of path into slot.
static void M_AddLoad(
    const uint16_t time, const int32_t slot, const char *const path)
{
    uint8_t args[64] = {};
    memcpy(args, &slot, sizeof(slot));
    const size_t size = strlen(path) + 1;
    memcpy(&args[sizeof(slot)], path, size);
    M_Add(time, ENDING_OP_LOAD_ANM, args, (uint8_t)(sizeof(slot) + size));
}

static RESULT M_Load(ENDING_SCRIPT *const out)
{
    return Ending_LoadScript(m_Bytes, m_Size, out);
}

TEST(reads_the_lines_paths_and_numbers_of_a_script)
{
    M_Begin();
    M_AddLoad(0, 1, "e00.anm");
    M_AddInts(0, ENDING_OP_SPRITE, 2, 1, 7, 3);
    M_AddPath(0, ENDING_OP_MUSIC, "bgm/th10_13.wav");
    M_AddInts(0, ENDING_OP_TEXT_COLOR, 0x604040, 0, 0, 1);
    M_AddLine(1, "Reimu came home.");
    M_AddInts(1, ENDING_OP_WAIT, 600, 0, 0, 1);
    M_AddInts(2, ENDING_OP_WAIT_PAGE, -1, 0, 0, 1);
    M_Add(3, ENDING_OP_FADE_OUT_MUSIC, nullptr, 0);
    M_AddInts(63, ENDING_OP_FADE_OUT, 60, 0, 0, 1);
    M_AddPath(123, ENDING_OP_NEXT_SCRIPT, "staff.msg");
    M_Add(0, ENDING_OP_END, nullptr, 0);

    ENDING_SCRIPT script;
    CHECK(Result_Log(M_Load(&script), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(script.count, 11);
    CHECK_EQ_INT(script.instrs[0].args[0], 1);
    CHECK_EQ_STR(script.instrs[0].text, "e00.anm");
    CHECK_EQ_INT(script.instrs[1].args[0], 2);
    CHECK_EQ_INT(script.instrs[1].args[1], 1);
    CHECK_EQ_INT(script.instrs[1].args[2], 7);
    CHECK(script.instrs[1].text == nullptr);
    CHECK_EQ_STR(script.instrs[2].text, "bgm/th10_13.wav");
    CHECK_EQ_INT(script.instrs[3].args[0], 0x604040);
    CHECK_EQ_INT(script.instrs[4].time, 1);
    CHECK_EQ_INT(script.instrs[4].opcode, ENDING_OP_TEXT);
    CHECK_EQ_STR(script.instrs[4].text, "Reimu came home.");
    CHECK_EQ_INT(script.instrs[6].args[0], -1);
    CHECK_EQ_INT(script.instrs[8].time, 63);
    CHECK_EQ_STR(script.instrs[9].text, "staff.msg");
    CHECK_EQ_INT(script.instrs[10].opcode, ENDING_OP_END);
    Ending_FreeScript(&script);
}

TEST(fails_on_an_unknown_opcode)
{
    M_Begin();
    M_Add(0, ENDING_OP_COUNT, nullptr, 0);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    ENDING_SCRIPT script;
    CHECK(!Result_Ignore(M_Load(&script)));
    CHECK_EQ_INT(script.count, 0);
    Ending_FreeScript(&script);
}

TEST(fails_on_too_few_argument_bytes)
{
    M_Begin();
    M_AddInts(0, ENDING_OP_SPRITE, 0, 0, 0, 2);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    ENDING_SCRIPT script;
    CHECK(!Result_Ignore(M_Load(&script)));
    Ending_FreeScript(&script);
}

TEST(fails_on_a_sprite_past_the_endings)
{
    M_Begin();
    M_AddInts(0, ENDING_OP_SPRITE, 16, 0, 0, 3);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    ENDING_SCRIPT script;
    CHECK(!Result_Ignore(M_Load(&script)));
    Ending_FreeScript(&script);
}

TEST(fails_on_a_text_without_its_nul)
{
    M_Begin();
    M_Add(0, ENDING_OP_MUSIC, "bgm", 3);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    ENDING_SCRIPT script;
    CHECK(!Result_Ignore(M_Load(&script)));
    Ending_FreeScript(&script);
}

TEST(fails_on_a_script_without_its_end)
{
    M_Begin();
    M_AddInts(0, ENDING_OP_WAIT, 60, 0, 0, 1);
    ENDING_SCRIPT script;
    CHECK(!Result_Ignore(M_Load(&script)));
    Ending_FreeScript(&script);
}

// Starts Reimu A from the title, on Easy or on Normal, and runs until the
// stage opens.
static void M_StartGame(const char *const case_name, const bool easy)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    if (easy) {
        MenuSetup_Press(m_Up);
    }
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
}

// Clears the stage, which opens the ending at the next calc.
static void M_ClearGame(void)
{
    Scene_Notify(SCENE_EVENT_GAME_CLEAR);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_ENDING));
}

// Writes the script built as name at the next start.
static void M_AddScript(const char *const name)
{
    MenuSetup_AddFile(name, m_Bytes, m_Size);
}

TEST(a_clear_on_easy_plays_the_bad_ending_to_the_title)
{
    M_Begin();
    M_AddLoad(0, 0, "e00.anm");
    M_AddInts(0, ENDING_OP_SPRITE, 0, 0, 1, 3);
    M_AddPath(0, ENDING_OP_MUSIC, "bgm/th10_13.wav");
    M_AddLine(0, "Morning at the shrine.");
    M_AddInts(0, ENDING_OP_WAIT, 5, 0, 0, 1);
    M_Add(2, ENDING_OP_END, nullptr, 0);
    M_AddScript("e00.msg");

    M_StartGame("ending_bad", true);
    M_ClearGame();
    CHECK(g_Progress->settings.bad_endings[CHARACTER_REIMU][0]);
    CHECK(!g_Progress->settings.cleared[CHARACTER_REIMU][0]);
    // The load takes the first calc, the rest of the script the next.
    CHECK(Anm_GetFile(M_FIRST_SLOT) != nullptr);
    MenuSetup_Run(1);
    CHECK(g_Progress->settings.bgm_heard[15]);
    MenuSetup_Run(4);
    CHECK(Scene_IsOpen(SCENE_ENDING));
    MenuSetup_Run(4);
    CHECK(!Scene_IsOpen(SCENE_ENDING));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(Anm_GetFile(M_FIRST_SLOT) == nullptr);
    MenuSetup_Stop();
}

// Returns the VM of script of slot, nullptr for none.
static const ANM_VM *M_FindScript(const int32_t slot, const int32_t script)
{
    for (ANM_ID id = 1; id < 0x400; id++) {
        const ANM_VM *const vm = Anm_Find(id);
        if (vm != nullptr && vm->file == slot && vm->script_index == script) {
            return vm;
        }
    }
    return nullptr;
}

// The lines run text.anm's scripts, which move them over the pictures,
// as the original's (0x0040ba90) do.
TEST(a_line_shows_from_text_anm)
{
    M_Begin();
    M_AddLine(0, "Morning at the shrine.");
    M_AddInts(0, ENDING_OP_WAIT, -1, 0, 0, 1);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    M_AddScript("e00.msg");

    M_StartGame("ending_line", true);
    M_ClearGame();
    MenuSetup_Run(2);
    const ANM_VM *const line = M_FindScript(M_TEXT_SLOT, M_FIRST_LINE_SCRIPT);
    CHECK(line != nullptr && line->visible);
    CHECK(M_FindScript(ASCII_SLOT, M_FIRST_LINE_SCRIPT) == nullptr);
    MenuSetup_Stop();
}

// Counts the VMs that run a script of slot and are not removed.
static int32_t M_CountFile(const int32_t slot)
{
    int32_t count = 0;
    for (ANM_ID id = 1; id < 0x400; id++) {
        const ANM_VM *const vm = Anm_Find(id);
        count += vm != nullptr && vm->file == slot && !vm->removing;
    }
    return count;
}

// The interface's frame goes with the stage, as in the original
// (0x004145f0), so the pictures fade in over nothing.
TEST(the_ending_removes_the_interface_frame)
{
    M_Begin();
    M_AddInts(0, ENDING_OP_WAIT, -1, 0, 0, 1);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    M_AddScript("e00.msg");

    M_StartGame("ending_frame", true);
    CHECK(M_CountFile(GUI_SLOT) > 0);
    M_ClearGame();
    CHECK_EQ_INT(M_CountFile(GUI_SLOT), 0);
    MenuSetup_Stop();
}

// Returns the queued string at x, y, nullptr for none.
static const ASCII_STRING *M_FindAscii(const float x, const float y)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (string->pos.x == x && string->pos.y == y) {
            return string;
        }
    }
    return nullptr;
}

TEST(a_ranking_score_takes_a_name_after_the_ending)
{
    M_Begin();
    M_Add(0, ENDING_OP_END, nullptr, 0);
    M_AddScript("e00.msg");

    M_StartGame("ending_score", true);
    Session_AddScore(50000000);
    M_ClearGame();
    for (int32_t i = 0; i < 10 && !Scene_IsOpen(SCENE_SCORE_ENTRY); i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!Scene_IsOpen(SCENE_ENDING));
    CHECK(Menu_IsShown(M_TITLE_FRAME_SCRIPT));
    CHECK_EQ_INT(g_ScoresBoard->entry, 0);
    // As the original's title screen: 7 calcs before input.
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_NAME_ENTRY);
    CHECK_EQ_INT(g_Menu->phase, SCORES_NAME_WAIT);
    CHECK(g_Progress->settings.bgm_heard[17]);
    MenuSetup_Run(6);
    CHECK_EQ_INT(g_Menu->phase, SCORES_NAME_WAIT);
    // Nothing shows until the wait passes.
    CHECK(M_FindAscii(48.0f, 160.0f) == nullptr);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_Menu->phase, SCORES_NAME_EDIT);
    // The rows as the player data screen's, outside the play area
    // (0x00433230).
    const ASCII_STRING *const row = M_FindAscii(48.0f, 160.0f);
    CHECK(row != nullptr);
    if (row != nullptr) {
        CHECK(!row->in_play_area);
        CHECK_EQ_INT(row->color, 0xffffffff);
        CHECK(strncmp(row->text, " 1  ", 4) == 0);
    }
    CHECK(M_FindAscii(212.0f, 360.0f) != nullptr);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Left);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Shoot);
    // Then 6 calcs to close, and the replay save a calc later.
    CHECK_EQ_INT(g_Menu->phase, SCORES_NAME_LEAVE);
    CHECK(M_FindAscii(48.0f, 160.0f) == nullptr);
    MenuSetup_Run(4);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAY_SAVE);
    CHECK_EQ_INT(g_Menu->phase, SCORES_SAVE_PHASE_OPEN);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK_EQ_INT(g_Menu->phase, SCORES_SAVE_PHASE_WAIT);
    CHECK(M_FindAscii(58.0f, 80.0f) == nullptr);
    MenuSetup_Run(7);
    CHECK_EQ_INT(g_Menu->phase, SCORES_SAVE_PHASE_SLOTS);
    CHECK(M_FindAscii(58.0f, 80.0f) != nullptr);
    CHECK(!Scene_IsOpen(SCENE_ENDING));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    const SCORE_RECORD *const record = Progress_GetRecord(CHARACTER_REIMU, 0);
    const HIGH_SCORE *const best = &record->high_scores[DIFFICULTY_EASY][0];
    CHECK_EQ_INT(best->score, 50000000);
    CHECK_EQ_INT(best->stage, HIGH_SCORE_CLEARED_STAGE);
    CHECK(memcmp(best->name, "A       ", 9) == 0);
    MenuSetup_Stop();
}

// Bounds the calcs from the ending to the replay save over the title, and
// outlasts the wait of its slot list and its closing.
#define M_SAVE_OPEN_TICKS 60
#define M_SAVE_WAIT_TICKS 8

TEST(a_clear_saves_its_replay_over_the_title)
{
    M_Begin();
    M_Add(0, ENDING_OP_END, nullptr, 0);
    M_AddScript("e00.msg");

    M_StartGame("ending_replay_save", true);
    M_ClearGame();
    // The score reaches no entry: ok closes the name entry.
    for (int32_t i = 0;
         i < M_SAVE_OPEN_TICKS && !Scene_IsOpen(SCENE_REPLAY_SAVE); i++) {
        const bool entry = Scene_IsOpen(SCENE_SCORE_ENTRY);
        if (entry && g_Menu->phase == SCORES_NAME_EDIT) {
            MenuSetup_Press(m_Shoot);
        } else {
            MenuSetup_Run(1);
        }
    }
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(g_ScoresBoard->over_title);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAY_SAVE);
    MenuSetup_Run(M_SAVE_WAIT_TICKS);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_NAME);
    // The name takes input at once: A, then up and left to end.
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_ScoresBoard->cell, SCORES_END_CELL);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_SLOTS);
    const SAVED_REPLAY *const slot = Saves_GetSlot(0);
    CHECK(slot->valid);
    CHECK(strncmp(slot->summary.name, "A", 1) == 0);
    CHECK_EQ_INT(slot->summary.last_stage, 8);
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_LEAVE);
    MenuSetup_Run(M_SAVE_WAIT_TICKS);
    CHECK(!Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    MenuSetup_Stop();
}

TEST(the_shoot_button_passes_a_wait)
{
    M_Begin();
    M_AddInts(0, ENDING_OP_WAIT, -1, 0, 0, 1);
    M_Add(0, ENDING_OP_END, nullptr, 0);
    M_AddScript("e00.msg");

    M_StartGame("ending_wait", true);
    M_ClearGame();
    MenuSetup_Run(1200);
    CHECK(Scene_IsOpen(SCENE_ENDING));
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}

TEST(a_good_ending_goes_on_to_the_staff_roll)
{
    M_Begin();
    M_AddLine(0, "Congratulations!");
    M_AddPath(1, ENDING_OP_NEXT_SCRIPT, "staff.msg");
    M_Add(1, ENDING_OP_END, nullptr, 0);
    M_AddScript("e06.msg");
    M_Begin();
    M_AddLoad(0, 0, "staff.anm");
    M_AddPath(0, ENDING_OP_MUSIC, "bgm/th10_14.wav");
    M_AddInts(0, ENDING_OP_SPRITE_NORMAL, 6, 0, 32, 3);
    M_AddInts(0, ENDING_OP_SPRITE_HARD, 7, 0, 33, 3);
    M_AddInts(1, ENDING_OP_WAIT, -1, 0, 0, 1);
    M_Add(1, ENDING_OP_END, nullptr, 0);
    M_AddScript("staff.msg");

    M_StartGame("ending_good", false);
    M_ClearGame();
    CHECK(g_Progress->settings.cleared[CHARACTER_REIMU][0]);
    CHECK(g_Progress->settings.any_cleared);
    MenuSetup_Run(3);
    CHECK(g_Progress->settings.bgm_heard[16]);
    CHECK(Scene_IsOpen(SCENE_ENDING));
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}

// Reads the retail file at path.
static RESULT M_ReadRetail(const char *const path, ENDING_SCRIPT *const out)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const size_t size = Reader_Remaining(&reader);
    const RESULT result =
        Ending_LoadScript(Reader_Borrow(&reader, size), size, out);
    Reader_Close(&reader);
    return result;
}

TEST(every_retail_ending_loads)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < ENDING_COUNT; i++) {
        ENDING_SCRIPT script;
        CHECK(Result_Log(
            M_ReadRetail(g_EndingPaths[i], &script), LOG_LEVEL_ERROR));
        CHECK(script.count > 0);
        CHECK_EQ_INT(script.instrs[0].opcode, ENDING_OP_LOAD_ANM);
        // Only the good endings go on to the staff roll.
        const ENDING_INSTR *const last = &script.instrs[script.count - 2];
        const bool good = i >= ENDING_COUNT / 2;
        CHECK_EQ_INT(last->opcode == ENDING_OP_NEXT_SCRIPT, good);
        if (good) {
            CHECK_EQ_STR(last->text, "staff.msg");
        }
        printf("%s: %d instructions\n", g_EndingPaths[i], script.count);
        Ending_FreeScript(&script);
    }
    ENDING_SCRIPT staff;
    CHECK(Result_Log(M_ReadRetail("staff.msg", &staff), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(staff.instrs[staff.count - 1].opcode, ENDING_OP_END);
    Ending_FreeScript(&staff);
    NullHost_CloseFiles();
}
