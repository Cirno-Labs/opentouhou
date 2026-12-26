#include "replay/harness/native.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/input/names.h"
#include "core/input/schema.h"
#include "core/vfs.h"

#include <string.h>

// Runs a two-player fake game under Native_Main and checks which player's
// input each binding drives and which pad press the host reports.

#define M_FRAMES 4

typedef struct {
    bool shoot;
} M_INPUT;

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(M_INPUT, shoot, "z", nullptr, nullptr),
};

static const INPUT_SCHEMA m_Schema = INPUT_SCHEMA_OF(M_INPUT, m_Actions, 2);

static const COLUMN m_Columns[] = {
    { "p1_shoot", COLUMN_U32 },
    { "p2_shoot", COLUMN_U32 },
};

static const BINDING m_Bindings[] = {
    { "shoot", 0x1, nullptr, 0 },
    { "p2_shoot", 0x10000, "shoot", 1 },
};

static const BINDING m_BadBindings[] = {
    { "shoot", 0x1, nullptr, 0 },
    { "p2_shoot", 0x10000, "shoot", 2 },
};

static HARNESS_GAME m_Game = {
    .id = "two",
    .version = "1",
    .frame_rate = 60.0,
    .width = 4,
    .height = 2,
    .draw_frames = 1,
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .columns_version = 1,
};

static DRIVER *m_Driver;
static int32_t m_Frame;
static M_INPUT m_Seen[M_FRAMES][2];
// Holds the name of the pad press that each frame's tick saw, or "".
static char m_Pads[M_FRAMES][INPUT_BINDING_NAME_SIZE];
// Holds the name of the key press that each frame's tick saw, or "".
static char m_Keys[M_FRAMES][INPUT_BINDING_NAME_SIZE];
// The port's private_paths for the next capture, and a file that M_Capture
// puts among the data, or nullptr.
static const char *const *m_Private;
static size_t m_PrivateCount;
static const char *m_DataFile;
// Holds whether the game found m_DataFile in its data as it started.
static bool m_SawDataFile;

static RESULT M_Init(void)
{
    m_SawDataFile =
        m_DataFile != nullptr && Vfs_Exists(Host_GetFiles(), m_DataFile);
    return OK;
}

static bool M_Tick(const void *const input)
{
    const M_INPUT *const players = input;
    if (m_Frame < M_FRAMES) {
        m_Seen[m_Frame][0] = players[0];
        m_Seen[m_Frame][1] = players[1];
        INPUT_BINDING pad;
        if (Host_GetPadPress(&pad)) {
            Input_BindingName(pad, m_Pads[m_Frame]);
        }
        INPUT_BINDING key;
        if (Host_GetKeyPress(&key)) {
            Input_BindingName(key, m_Keys[m_Frame]);
        }
    }
    m_Frame++;
    Driver_EndCalc(m_Driver);
    return true;
}

static void M_Shutdown(void)
{
}

static const GAME_DESC m_Desc = {
    .id = "two",
    .title = "Two",
    .version = "1",
    .logical_width = 4,
    .logical_height = 2,
    .input_schema = &m_Schema,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};

static void M_Sample(void *const context, uint32_t *const row)
{
    const int32_t frame = m_Frame - 1;
    row[0] = m_Seen[frame][0].shoot;
    row[1] = m_Seen[frame][1].shoot;
}

static bool M_Idle(void *const context)
{
    return false;
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    m_Driver = driver;
}

// Captures text, a script, under Native_Main with bindings, and returns its
// exit status.
static int M_Capture(
    const char *const name, const char *const text,
    const BINDING *const bindings, const size_t binding_count)
{
    char *const root = TestDir_Prepare(name);
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "two.othtc");
    char *const out = TestDir_Join(root, "out");
    TestDir_Write(script, text, strlen(text));
    if (m_DataFile != nullptr) {
        char *const data_file = TestDir_Join(root, m_DataFile);
        TestDir_Write(data_file, "x", 1);
        Mem_Free(data_file);
    }
    m_Game.bindings = bindings;
    m_Game.binding_count = binding_count;
    m_Frame = 0;
    memset(m_Seen, 0, sizeof(m_Seen));
    memset(m_Pads, 0, sizeof(m_Pads));
    memset(m_Keys, 0, sizeof(m_Keys));
    const NATIVE_PORT port = {
        .port = {
            .game = &m_Game,
            .sample = M_Sample,
            .idle = M_Idle,
        },
        .game = &m_Desc,
        .hook = M_Hook,
        .private_paths = m_Private,
        .private_count = m_PrivateCount,
    };
    char *argv[] = {
        "two",  "capture", case_path, "--data",     root,    "--script",
        script, "--out",   out,       "--headless", nullptr,
    };
    const int status = Native_Main(&port, ARRAY_SIZE(argv) - 1, argv);
    Mem_Free(out);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
    return status;
}

static const char m_PlayersScript[] =
    "frames 4\ninput 1 p2_shoot\ninput 2 shoot\n";

TEST(a_binding_drives_the_input_of_its_player)
{
    CHECK_EQ_INT(
        M_Capture(
            "native_players", m_PlayersScript, m_Bindings,
            ARRAY_SIZE(m_Bindings)),
        0);
    CHECK_EQ_INT(m_Frame, M_FRAMES);
    CHECK(!m_Seen[0][0].shoot && !m_Seen[0][1].shoot);
    CHECK(!m_Seen[1][0].shoot && m_Seen[1][1].shoot);
    CHECK(m_Seen[2][0].shoot && !m_Seen[2][1].shoot);
}

TEST(a_binding_past_the_last_player_fails_the_run)
{
    CHECK_EQ_INT(
        M_Capture(
            "native_bad_player", m_PlayersScript, m_BadBindings,
            ARRAY_SIZE(m_BadBindings)),
        2);
    CHECK_EQ_INT(m_Frame, 0);
}

TEST(a_pad_button_going_down_is_pressed_once)
{
    const char text[] = "frames 4\npad 1 5+2\npad 3 2+5+7\n";
    CHECK_EQ_INT(
        M_Capture("native_pad", text, m_Bindings, ARRAY_SIZE(m_Bindings)), 0);
    CHECK_EQ_INT(m_Frame, M_FRAMES);
    CHECK_EQ_STR(m_Pads[0], "");
    CHECK_EQ_STR(m_Pads[1], "joy_button_2");
    CHECK_EQ_STR(m_Pads[2], "");
    CHECK_EQ_STR(m_Pads[3], "joy_button_7");
}

TEST(a_key_going_down_is_pressed_once)
{
    const char text[] = "frames 4\nkey 0 i\nkey 2 none\nkey 3 E\n";
    CHECK_EQ_INT(
        M_Capture("native_key", text, m_Bindings, ARRAY_SIZE(m_Bindings)), 0);
    CHECK_EQ_INT(m_Frame, M_FRAMES);
    CHECK_EQ_STR(m_Keys[0], "i");
    CHECK_EQ_STR(m_Keys[1], "");
    CHECK_EQ_STR(m_Keys[2], "");
    CHECK_EQ_STR(m_Keys[3], "e");
}

TEST(a_private_path_in_the_data_is_hidden_from_the_game)
{
    static const char *const private_paths[] = { "save.dat" };
    m_DataFile = "SAVE.DAT";
    CHECK_EQ_INT(
        M_Capture(
            "native_shown", m_PlayersScript, m_Bindings,
            ARRAY_SIZE(m_Bindings)),
        0);
    CHECK(m_SawDataFile);
    m_Private = private_paths;
    m_PrivateCount = ARRAY_SIZE(private_paths);
    const int status = M_Capture(
        "native_private", m_PlayersScript, m_Bindings, ARRAY_SIZE(m_Bindings));
    m_Private = nullptr;
    m_PrivateCount = 0;
    m_DataFile = nullptr;
    CHECK_EQ_INT(status, 0);
    CHECK_EQ_INT(m_Frame, M_FRAMES);
    CHECK(!m_SawDataFile);
}
