#include "replay/harness/native.h"
#include "replay/th04/harness.h"
#include "th04/hooks.h"
#include "th04/program.h"
#include "th04/random.h"

typedef struct {
    DRIVER *driver;
    INPUT_FRAME result;
    uint16_t random;
} TH04_NATIVE;

static bool M_Idle(void *context)
{
    return false;
}

static void M_Seed(void *context)
{
    Random_Reset();
}

static void M_Sample(void *const context, uint32_t *const row)
{
    const TH04_NATIVE *const native = context;
    row[TH04_COLUMN_actions] = native->result.actions;
    row[TH04_COLUMN_focus] = native->result.focus;
    row[TH04_COLUMN_random_result] = native->random;
}

static void M_VSync(void *const context)
{
    TH04_NATIVE *const native = context;
    Driver_EndCalc(native->driver);
    PROGRAM_VIEW view;
    Program_GetView(&view);
    native->result = view.input;
    native->random = Random_Next();
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    TH04_NATIVE *const native = context;
    native->driver = driver;
    Hooks_Set((HOOKS) { .on_vsync = M_VSync, .arg = native });
}

static bool M_Tick(const void *const input)
{
    g_GameDesc.tick(input);
    return true;
}

int main(int argc, char **argv)
{
    TH04_NATIVE native = {};
    GAME_DESC game = g_GameDesc;
    game.tick = M_Tick;
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th04Harness,
            .context = &native,
            .sample = M_Sample,
            .idle = M_Idle,
            .seed = M_Seed,
        },
        .game = &game,
        .hook = M_Hook,
    };
    const int result = Native_Main(&port, argc, argv);
    Hooks_Set((HOOKS) {});
    return result;
}
