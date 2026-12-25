#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_strings.h"
#include "tests/th01/fakes/program.h"
#include "tests/th01/fakes/scene.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_wait.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/saves.h"
#include "th01/black_out.h"
#include "th01/display/video.h"
#include "th01/high_scores.h"
#include "th01/input.h"
#include "th01/scenes/ending.h"
#include "th01/scenes/name_entry.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/vfs.h"

#include <string.h>

// A fake th01/scenes/ending.c and th01/black_out.c: the result that the name
// entry reads after the ending, and the black-out back to OP that follows it,
// which ends after two ticks.
typedef struct {
    END_RESULT result;
    int switch_begins;
    int switch_ticks;
} FAKE_ENDING;

static FAKE_ENDING m_Ending;

const END_RESULT *const g_EndResult = &m_Ending.result;

const SCENE_STRATEGY g_SceneEnding = {};

void BlackOut_Begin(BLACK_OUT *const black_out)
{
    m_Ending.switch_begins++;
}

bool BlackOut_Tick(BLACK_OUT *const black_out)
{
    m_Ending.switch_ticks++;
    return m_Ending.switch_ticks == 2;
}

typedef struct {
    ARENA arena;
    char *directory;
    VFS *user_files;
    NAME_ENTRY_ASSETS assets;
} FIXTURE;

static void M_Init(FIXTURE *const f, const char *const name)
{
    *f = (FIXTURE) {};
    Wait_BeginApplication();
    Input_Clear();
    Arena_Create(&f->arena, "score", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&f->arena));
    // The archive lacks GAME_O.GRP; the test builds the image itself.
    f->directory = TestDir_Prepare(name);
    f->user_files = Vfs_Create(&g_HeapAllocator);
    CHECK(
        Result_Ignore(Vfs_MountDir(f->user_files, "", f->directory, 0, true)));
    fake_ProgramUserFiles = f->user_files;
    CHECK(Result_Ignore(HighScores_Load()));
    // Writes the default lists the load queued, as the program does at the
    // end of its tick.
    CHECK(Result_Ignore(HighScores_FlushSaves()));
    f->assets = (NAME_ENTRY_ASSETS) {};
    f->assets.gameover.pixels = Arena_Alloc(&f->arena, VIDEO_PAGE_SIZE);
    memset(f->assets.gameover.pixels, 1, VIDEO_PAGE_SIZE);
    for (int32_t i = 0; i < 16; i++) {
        f->assets.gameover.palette[i] = (GFX_COLOR) { 255, 255, 255, 255 };
    }
}

static void M_Free(FIXTURE *const f)
{
    g_SceneNameEntry.end(0);
    fake_ProgramUserFiles = nullptr;
    Vfs_Destroy(f->user_files);
    Mem_Free(f->directory);
    Arena_Free(&f->arena);
}

// Begins the name entry from Game Over, for stage 13 of Makai, or from
// the ending, on Normal.
static void M_Begin(FIXTURE *const f, const SCENE from, const int32_t score)
{
    fake_Assets.name_entry = f->assets;
    SESSION *const session = TestSession_Edit();
    session->settings.difficulty = 1;
    session->score = (uint32_t)score;
    session->stage_id = 12;
    session->route = SESSION_ROUTE_MAKAI;
    memset(&m_Ending, 0, sizeof(m_Ending));
    m_Ending.result.score = (uint32_t)score;
    m_Ending.result.difficulty = 1;
    m_Ending.result.route = SESSION_END_MAKAI;
    CHECK(Result_Ignore(g_SceneNameEntry.begin(from)));
}

// Runs one tick on raw. Returns true when the name entry completes: it
// returns to Game Over, or begins the switch back to OP after the ending.
static bool M_Tick(const INPUT_SAMPLE raw)
{
    Wait_VSync();
    Input_Store(&raw);
    const int switch_begins = m_Ending.switch_begins;
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    g_SceneNameEntry.update();
    return fake_Scene.event == SCENE_EVENT_DONE
        || m_Ending.switch_begins > switch_begins;
}

// Senses a release and then raw, as the ending does, and applies it.
static bool M_Press(const INPUT_SAMPLE raw)
{
    Input_SenseEnding(&(INPUT_SAMPLE) {});
    Input_SenseEnding(&raw);
    return NameEntry_OnInput();
}

// Writes the queued lists and returns the Normal list read back.
static HIGH_SCORE_LIST M_Saved(const FIXTURE *const f)
{
    CHECK(Result_Ignore(HighScores_FlushSaves()));
    HIGH_SCORES loaded;
    CHECK(Result_Ignore(Saves_LoadHighScores(nullptr, f->user_files, &loaded)));
    return loaded.lists[1];
}

static bool M_Hole(const int32_t row, const int32_t column)
{
    return ((row == 1 || row == 3) && column >= 8)
        || (row == 5 && column > 10 && column < 15);
}

// Returns the highlighted cell of the alphabet as row * 18 + column, read
// from its reversed box, or -1 if none or several are.
static int32_t M_Selected(void)
{
    int32_t found = -1;
    for (int32_t row = 0; row < 6; row++) {
        for (int32_t column = 0; column < 18; column++) {
            if (M_Hole(row, column)
                || g_Video->pages[0][(240 + row * 24) * 640 + 32 + column * 32]
                    != 3) {
                continue;
            }
            if (found >= 0) {
                return -1;
            }
            found = row * 18 + column;
        }
    }
    return found;
}

TEST(gameover_fades_before_input_and_preserves_shared_counters)
{
    FIXTURE f;
    M_Init(&f, "gameover");
    Th01Test_SetVSync(100, 65516);
    const uint64_t edges = g_WaitVSync->edges;
    M_Begin(&f, SCENE_GAME_OVER, 9999);
    CHECK_EQ_INT(g_WaitVSync->count1, 100);
    CHECK(!M_Tick((INPUT_SAMPLE) { .shot = true }));
    CHECK_EQ_INT(g_Video->palette[0].red, 17);
    CHECK_EQ_INT(M_Selected(), -1);
    for (int32_t i = 0; i < 15; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(M_Selected(), 0);
    CHECK_EQ_INT(g_WaitVSync->count1, 116);
    CHECK_EQ_INT(g_WaitVSync->count2, 65532);
    CHECK_EQ_INT(g_WaitVSync->edges - edges, 16);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 639], 1);
    CHECK_EQ_INT(g_Video->palette[7].red, 255);
    CHECK(M_Saved(&f).entries[0].score != 9999);
    CHECK(M_Tick((INPUT_SAMPLE) { .ok = true }));
    CHECK_EQ_INT(g_WaitVSync->count1, 117);
    CHECK(!g_Input->ok);
    const HIGH_SCORE_LIST saved = M_Saved(&f);
    CHECK_EQ_STR(saved.entries[0].name, "                ");
    CHECK_EQ_STR(saved.entries[0].route, "魔");
    CHECK_EQ_INT(saved.entries[0].stage, 13);
    CHECK_EQ_INT(saved.entries[0].score, 9999);
    M_Free(&f);
}

TEST(name_slots_edit_and_gameover_last_slot_jumps_to_enter)
{
    FIXTURE f;
    M_Init(&f, "name");
    M_Begin(&f, SCENE_ENDING, 9000);
    for (int32_t i = 0; i < 9; i++) {
        CHECK(!M_Press((INPUT_SAMPLE) { .shot = true }));
        CHECK(!M_Press((INPUT_SAMPLE) { .right = true }));
    }
    CHECK_EQ_INT(M_Selected(), 9);
    CHECK(M_Tick((INPUT_SAMPLE) { .ok = true }));
    const HIGH_SCORE_LIST first = M_Saved(&f);
    CHECK_EQ_STR(first.entries[0].name, "ａｂｃｄｅｆｇｉ");

    M_Begin(&f, SCENE_GAME_OVER, 9000);
    for (int32_t i = 0; i < 16; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(M_Selected(), 0);
    for (int32_t i = 0; i < 8; i++) {
        CHECK(!M_Press((INPUT_SAMPLE) { .shot = true }));
        if (i < 7) {
            CHECK(!M_Press((INPUT_SAMPLE) { .right = true }));
        }
    }
    CHECK_EQ_INT(M_Selected(), 5 * 18 + 17);
    CHECK(!M_Press((INPUT_SAMPLE) { .strike = true }));
    for (int32_t i = 0; i < 3; i++) {
        CHECK(!M_Press((INPUT_SAMPLE) { .left = true }));
    }
    CHECK_EQ_INT(M_Selected(), 5 * 18 + 10);
    CHECK(!M_Press((INPUT_SAMPLE) { .shot = true }));
    CHECK_EQ_INT(M_Selected(), 5 * 18 + 10);
    CHECK(!M_Press((INPUT_SAMPLE) { .right = true }));
    CHECK_EQ_INT(M_Selected(), 5 * 18 + 15);
    CHECK(!M_Press((INPUT_SAMPLE) { .shot = true }));
    CHECK(!M_Press((INPUT_SAMPLE) { .right = true }));
    CHECK(!M_Press((INPUT_SAMPLE) { .shot = true }));
    CHECK(!M_Press((INPUT_SAMPLE) { .right = true }));
    CHECK(M_Press((INPUT_SAMPLE) { .shot = true }));
    CHECK(M_Tick((INPUT_SAMPLE) { .ok = true }));
    const HIGH_SCORE_LIST second = M_Saved(&f);
    CHECK_EQ_STR(second.entries[0].name, "ａｂｃｄｅｆ　ｈ");
    M_Free(&f);
}

TEST(grid_navigation_wraps_and_skips_every_hole)
{
    FIXTURE f;
    M_Init(&f, "grid");
    M_Begin(&f, SCENE_ENDING, 9000);
    const INPUT_SAMPLE moves[] = {
        { .right = true },
        { .down = true },
        { .left = true },
        { .up = true },
    };
    for (int32_t pass = 0; pass < 4; pass++) {
        for (int32_t step = 0; step < 6 * 19; step++) {
            const INPUT_SAMPLE move =
                step % 19 == 18 ? moves[(pass + 1) % 4] : moves[pass];
            CHECK(!M_Press(move));
            const int32_t cell = M_Selected();
            CHECK(cell >= 0);
            CHECK(!M_Hole(cell / 18, cell % 18));
            CHECK(!g_Input->up && !g_Input->down && g_Input->horizontal == 0);
        }
    }
    M_Free(&f);

    M_Init(&f, "grid-special");
    M_Begin(&f, SCENE_ENDING, 9000);
    CHECK(!M_Press((INPUT_SAMPLE) { .left = true }));
    CHECK_EQ_INT(M_Selected(), 17);
    CHECK(!M_Press((INPUT_SAMPLE) {
        .down = true,
        .shot = true,
        .strike = true,
    }));
    CHECK_EQ_INT(M_Selected(), 2 * 18 + 17);
    CHECK(g_Input->shot && g_Input->strike);
    CHECK(!M_Press((INPUT_SAMPLE) { .left = true, .right = true }));
    CHECK_EQ_INT(g_Input->horizontal, INPUT_BOTH);
    CHECK_EQ_INT(M_Selected(), 2 * 18 + 17);
    M_Free(&f);
}

TEST(results_input_wait_resets_at_entry_and_preserves_elapsed_count)
{
    FIXTURE f;
    M_Init(&f, "wait");
    M_Begin(&f, SCENE_ENDING, 9000);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!M_Tick((INPUT_SAMPLE) { .shot = true }));
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 4);
    CHECK(!M_Tick((INPUT_SAMPLE) {}));
    CHECK(!M_Tick((INPUT_SAMPLE) { .shot = true }));
    bool done = false;
    for (int32_t i = 0; i < 8 && !done; i++) {
        done = M_Tick((INPUT_SAMPLE) { .ok = true });
    }
    CHECK(done);
    const HIGH_SCORE_LIST saved = M_Saved(&f);
    CHECK_EQ_STR(saved.entries[0].name, "ａａ            ");
    M_Free(&f);
}

TEST(nonqualifying_score_waits_for_a_sensed_press_and_release)
{
    FIXTURE f;
    M_Init(&f, "nonqualifying");
    M_Begin(&f, SCENE_ENDING, -1);
    CHECK_EQ_INT(M_Selected(), -1);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!M_Tick((INPUT_SAMPLE) {}));
    }
    CHECK(!M_Tick((INPUT_SAMPLE) { .shot = true }));
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    M_Begin(&f, SCENE_ENDING, -1);
    CHECK(!M_Tick((INPUT_SAMPLE) { .ok = true }));
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    M_Free(&f);
}

TEST(results_retain_background_palette)
{
    FIXTURE f;
    M_Init(&f, "background");
    memset(g_Video->pages[0], 4, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    Video_SetDac(7, 2, 4, 6);
    M_Begin(&f, SCENE_ENDING, 9000);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 639], 4);
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 639], 6);
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    CHECK_EQ_INT(g_Video->palette[7].red, 34);
    CHECK_EQ_INT(g_Video->palette[7].green, 68);
    M_Free(&f);
}

// Moves down and back up until name entry ends; returns the moves.
static int32_t M_MoveUntilDone(const int32_t limit)
{
    int32_t moves = 0;
    for (int32_t i = 0; i < limit; i++) {
        const INPUT_SAMPLE move = { .down = moves % 2 == 0, .up = moves % 2 };
        if (M_Tick((INPUT_SAMPLE) {})) {
            return moves;
        }
        if (M_Tick(move)) {
            return moves;
        }
        moves++;
        for (int32_t wait = 0; wait < 4; wait++) {
            if (M_Tick((INPUT_SAMPLE) {})) {
                return moves;
            }
        }
    }
    return -1;
}

TEST(only_gameover_entry_times_out_after_a_thousand_inputs)
{
    FIXTURE f;
    M_Init(&f, "timeout");
    M_Begin(&f, SCENE_ENDING, 9000);
    CHECK_EQ_INT(M_MoveUntilDone(1100), -1);
    M_Begin(&f, SCENE_GAME_OVER, 9000);
    for (int32_t i = 0; i < 16; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(M_MoveUntilDone(1100), 1000);
    const HIGH_SCORE_LIST saved = M_Saved(&f);
    CHECK_EQ_STR(saved.entries[0].name, "                ");
    M_Free(&f);
}

TEST(results_ignore_keypad_and_never_generate_bomb_taps)
{
    FIXTURE f;
    M_Init(&f, "keypad");
    M_Begin(&f, SCENE_ENDING, 9000);
    CHECK(
        !M_Tick((INPUT_SAMPLE) { .keypad_down = true, .keypad_right = true }));
    CHECK_EQ_INT(M_Selected(), 0);
    CHECK(!M_Tick((INPUT_SAMPLE) { .down = true }));
    CHECK_EQ_INT(M_Selected(), 18);
    for (int32_t i = 0; i < 5; i++) {
        Input_SenseEnding(&(INPUT_SAMPLE) {});
        Input_SenseEnding(&(INPUT_SAMPLE) { .shot = true, .strike = true });
    }
    CHECK(!g_Input->bomb);
    CHECK_EQ_INT(g_Input->shot_presses, 0);
    CHECK_EQ_INT(g_Input->strike_presses, 0);
    M_Free(&f);
}

TEST(ending_entry_switches_back_to_opening_after_name_entry)
{
    FIXTURE f;
    M_Init(&f, "switch");
    M_Begin(&f, SCENE_ENDING, 9000);
    CHECK(M_Tick((INPUT_SAMPLE) { .ok = true }));
    CHECK_EQ_INT(m_Ending.switch_begins, 1);
    const HIGH_SCORE_LIST saved = M_Saved(&f);
    CHECK_EQ_STR(saved.entries[0].route, "完");
    CHECK_EQ_INT(saved.entries[0].stage, SCORE_STAGE_MAKAI_CLEAR);
    CHECK_EQ_INT(saved.entries[0].score, 9000);
    CHECK(!M_Tick((INPUT_SAMPLE) {}));
    CHECK(fake_Scene.event == FAKE_SCENE_NO_EVENT);
    TestSession_Edit()->high_score = 888;
    TestSession_Edit()->ending = SESSION_END_MAKAI;
    TestSession_Edit()->lives = 7;
    CHECK(!M_Tick((INPUT_SAMPLE) {}));
    CHECK(fake_Scene.event == SCENE_EVENT_RUN_OVER);
    CHECK_EQ_INT(m_Ending.switch_begins, 1);
    CHECK_EQ_INT(g_Session->score, 0);
    CHECK_EQ_INT(g_Session->ending, SESSION_END_NONE);
    CHECK_EQ_INT(g_Session->stage_id, 0);
    CHECK_EQ_INT(g_Session->high_score, 888);
    CHECK_EQ_INT(g_Session->lives, 7);
    M_Free(&f);
}

TEST(gameover_entry_names_the_route_from_the_stage)
{
    FIXTURE f;
    M_Init(&f, "route");
    fake_Assets.name_entry = f.assets;
    SESSION *const session = TestSession_Edit();
    session->settings.difficulty = 1;
    session->score = 9000;
    session->stage_id = 4;
    session->route = SESSION_ROUTE_MAKAI;
    CHECK(Result_Ignore(g_SceneNameEntry.begin(SCENE_GAME_OVER)));
    const HIGH_SCORE *const entry = &g_HighScores->lists[1].entries[0];
    CHECK_EQ_STR(entry->route, "社");
    CHECK_EQ_INT(entry->stage, 5);
    CHECK_EQ_INT(entry->score, 9000);
    M_Free(&f);
}

TEST(table_shows_stored_marks_through_strings_and_measures_the_stage)
{
    FIXTURE f;
    M_Init(&f, "marks");
    // The font holds only a solid "－"; every other cell stays blank.
    TEXT_GLYPH dash = { .code_point = 0xff0d, .width = 16 };
    memset(dash.rows, 0xff, sizeof(dash.rows));
    CHECK(Result_Ignore(FontAssets_LoadGlyphs(
        &dash, 1, Arena_Allocator(&f.arena), &f.assets.font)));
    TestStrings_Load(
        "[strings]\n"
        "NAME_ENTRY_STAGE_MAKAI = Makai\n"
        "NAME_ENTRY_ROUTE_NONE = ＿－\n"
        "NAME_ENTRY_DEFAULT_NAME = －\n");
    M_Begin(&f, SCENE_ENDING, 9000);
    TestStrings_Load(nullptr);
    const uint8_t *const page = g_Video->pages[0];
    // Row 0 is the new entry, in color 3; row 1 a default entry, in color
    // 7. Each column sits in the middle of a cell.
    const int32_t new_row = 72 * VIDEO_WIDTH;
    const int32_t default_row = 88 * VIDEO_WIDTH;
    const int32_t old_dash = 566; // where a 4-letter stage put the dash
    const int32_t moved_dash = 570; // after the 5 letters of "Makai"
    const int32_t name = 148; // the name's first cell
    const int32_t default_dash = 564; // after a two-digit stage
    const int32_t route_first = 580; // "＿": blank in this font
    const int32_t route_second = 596; // "－"
    CHECK(page[new_row + old_dash] != 3);
    CHECK_EQ_INT(page[new_row + moved_dash], 3);
    CHECK_EQ_INT(page[default_row + name], 7);
    CHECK_EQ_INT(page[default_row + default_dash], 7);
    CHECK(page[default_row + route_first] != 7);
    CHECK_EQ_INT(page[default_row + route_second], 7);
    M_Free(&f);
}
