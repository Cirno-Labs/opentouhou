#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th01/th01_wait.h"
#include "th01/assets/loaders/score_data.h"
#include "th01/input.h"
#include "th01/score.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    ARENA arena;
    char *directory;
    VFS *user_files;
    SCORE_ASSETS assets;
} FIXTURE;

static void M_Init(FIXTURE *const f, const char *const name)
{
    *f = (FIXTURE) {};
    Wait_BeginApplication();
    GameInput_Init();
    Arena_Init(&f->arena, "score", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&f->arena));
    // Score_LoadAssets loads the tables before it opens GAME_O.GRP, which
    // this archive lacks; the test builds the image itself.
    VFS *const archive = Vfs_Create(&g_HeapAllocator);
    f->directory = TestDir_Prepare(name);
    f->user_files = Vfs_Create(&g_HeapAllocator);
    CHECK(
        Result_Ignore(Vfs_MountDir(f->user_files, "", f->directory, 0, true)));
    CHECK(!Result_Ignore(Score_LoadAssets(
        archive, f->user_files, nullptr, Arena_Allocator(&f->arena),
        &f->assets)));
    Vfs_Destroy(archive);
    // Writes the default tables the load queued, as the program does at the
    // end of its tick.
    CHECK(Result_Ignore(Score_FlushSaves()));
    f->assets = (SCORE_ASSETS) {};
    f->assets.gameover.pixels = Arena_Alloc(&f->arena, VIDEO_PAGE_SIZE);
    memset(f->assets.gameover.pixels, 1, VIDEO_PAGE_SIZE);
    for (int32_t i = 0; i < 16; i++) {
        f->assets.gameover.palette[i] = (GFX_COLOR) { 255, 255, 255, 255 };
    }
}

static void M_Free(FIXTURE *const f)
{
    Score_Close();
    Vfs_Destroy(f->user_files);
    Mem_Free(f->directory);
    Arena_Free(&f->arena);
}

static void M_Begin(
    FIXTURE *const f, const SCORE_CONTEXT context, const int32_t score)
{
    const SCORE_ENTRY entry = { .score = score, .stage = 13, .route = "魔" };
    Score_Begin(&f->assets, context, 1, &entry);
}

static bool M_Tick(const INPUT_SAMPLE raw)
{
    Wait_VSync();
    return Score_Tick(&raw);
}

// Senses a release and then raw, as the ending does, and applies it.
static bool M_Press(const INPUT_SAMPLE raw)
{
    GameInput_SenseEnding(&(INPUT_SAMPLE) {});
    GameInput_SenseEnding(&raw);
    return Score_OnInput();
}

// Writes the queued tables and returns the Normal table read back.
static SCORE_TABLE M_Saved(const FIXTURE *const f)
{
    CHECK(Result_Ignore(Score_FlushSaves()));
    SCORE_SAVES loaded;
    CHECK(Result_Ignore(ScoreData_Load(nullptr, f->user_files, &loaded)));
    return loaded.tables[1];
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
    M_Begin(&f, SCORE_GAMEOVER, 9999);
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
    CHECK(!g_GameInput->ok);
    const SCORE_TABLE saved = M_Saved(&f);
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
    M_Begin(&f, SCORE_ENDING, 9000);
    for (int32_t i = 0; i < 9; i++) {
        CHECK(!M_Press((INPUT_SAMPLE) { .shot = true }));
        CHECK(!M_Press((INPUT_SAMPLE) { .right = true }));
    }
    CHECK_EQ_INT(M_Selected(), 9);
    CHECK(M_Tick((INPUT_SAMPLE) { .ok = true }));
    const SCORE_TABLE first = M_Saved(&f);
    CHECK_EQ_STR(first.entries[0].name, "ａｂｃｄｅｆｇｉ");

    M_Begin(&f, SCORE_GAMEOVER, 9000);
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
    const SCORE_TABLE second = M_Saved(&f);
    CHECK_EQ_STR(second.entries[0].name, "ａｂｃｄｅｆ　ｈ");
    M_Free(&f);
}

TEST(grid_navigation_wraps_and_skips_every_hole)
{
    FIXTURE f;
    M_Init(&f, "grid");
    M_Begin(&f, SCORE_ENDING, 9000);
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
            CHECK(
                !g_GameInput->up && !g_GameInput->down
                && g_GameInput->horizontal == 0);
        }
    }
    M_Free(&f);

    M_Init(&f, "grid-special");
    M_Begin(&f, SCORE_ENDING, 9000);
    CHECK(!M_Press((INPUT_SAMPLE) { .left = true }));
    CHECK_EQ_INT(M_Selected(), 17);
    CHECK(!M_Press((INPUT_SAMPLE) {
        .down = true,
        .shot = true,
        .strike = true,
    }));
    CHECK_EQ_INT(M_Selected(), 2 * 18 + 17);
    CHECK(g_GameInput->shot && g_GameInput->strike);
    CHECK(!M_Press((INPUT_SAMPLE) { .left = true, .right = true }));
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_BOTH);
    CHECK_EQ_INT(M_Selected(), 2 * 18 + 17);
    M_Free(&f);
}

TEST(results_input_wait_resets_at_entry_and_preserves_elapsed_count)
{
    FIXTURE f;
    M_Init(&f, "wait");
    M_Begin(&f, SCORE_ENDING, 9000);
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
    const SCORE_TABLE saved = M_Saved(&f);
    CHECK_EQ_STR(saved.entries[0].name, "ａａ            ");
    M_Free(&f);
}

TEST(nonqualifying_score_waits_for_a_sensed_press_and_release)
{
    FIXTURE f;
    M_Init(&f, "nonqualifying");
    M_Begin(&f, SCORE_ENDING, -1);
    CHECK_EQ_INT(M_Selected(), -1);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!M_Tick((INPUT_SAMPLE) {}));
    }
    CHECK(!M_Tick((INPUT_SAMPLE) { .shot = true }));
    CHECK(M_Tick((INPUT_SAMPLE) {}));
    M_Begin(&f, SCORE_ENDING, -1);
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
    M_Begin(&f, SCORE_ENDING, 9000);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 639], 4);
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 639], 6);
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    CHECK_EQ_INT(g_Video->palette[7].red, 34);
    CHECK_EQ_INT(g_Video->palette[7].green, 68);
    M_Free(&f);
}

// Moves down and back up until registration ends; returns the moves.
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
    M_Begin(&f, SCORE_ENDING, 9000);
    CHECK_EQ_INT(M_MoveUntilDone(1100), -1);
    M_Begin(&f, SCORE_GAMEOVER, 9000);
    for (int32_t i = 0; i < 16; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(M_MoveUntilDone(1100), 1000);
    const SCORE_TABLE saved = M_Saved(&f);
    CHECK_EQ_STR(saved.entries[0].name, "                ");
    M_Free(&f);
}

TEST(results_ignore_keypad_and_never_generate_bomb_taps)
{
    FIXTURE f;
    M_Init(&f, "keypad");
    M_Begin(&f, SCORE_ENDING, 9000);
    CHECK(
        !M_Tick((INPUT_SAMPLE) { .keypad_down = true, .keypad_right = true }));
    CHECK_EQ_INT(M_Selected(), 0);
    CHECK(!M_Tick((INPUT_SAMPLE) { .down = true }));
    CHECK_EQ_INT(M_Selected(), 18);
    for (int32_t i = 0; i < 5; i++) {
        GameInput_SenseEnding(&(INPUT_SAMPLE) {});
        GameInput_SenseEnding(&(INPUT_SAMPLE) { .shot = true, .strike = true });
    }
    CHECK(!g_GameInput->bomb);
    CHECK_EQ_INT(g_GameInput->shot_presses, 0);
    CHECK_EQ_INT(g_GameInput->strike_presses, 0);
    M_Free(&f);
}
