#include "replay/harness/native.h"
#include "replay/th04/harness.h"
#include "th04/hooks.h"
#include "th04/input.h"
#include "th04/program.h"
#include "th04/random.h"
#include "th04/wait.h"

#include <string.h>

typedef struct {
    DRIVER *driver;
    WAIT_CLOCK clock;
    INPUT_FRAME result;
    uint16_t random;
} TH04_NATIVE;

static TH04_NATIVE *m_Native;

static RESULT M_Init(void)
{
    Wait_Init(&m_Native->clock);
    Wait_Begin(&m_Native->clock, 0);
    memset(&m_Native->result, 0, sizeof(m_Native->result));
    m_Native->random = 0;
    return OK;
}

static void M_Shutdown(void)
{
    Wait_End(&m_Native->clock);
}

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
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    TH04_NATIVE *const native = context;
    native->driver = driver;
    Hooks_Set((HOOKS) { .on_vsync = M_VSync, .arg = native });
}

static bool M_Tick(const void *const input)
{
    if (Wait_HostTick(&m_Native->clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Native->clock);
        Input_Reset(&m_Native->result, input);
        m_Native->random = Random_Next();
    }
    return true;
}

int main(int argc, char **argv)
{
    TH04_NATIVE native = {};
    m_Native = &native;
    GAME_DESC game = g_GameDesc;
    game.init = M_Init;
    game.tick = M_Tick;
    game.shutdown = M_Shutdown;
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
    m_Native = nullptr;
    return result;
}
