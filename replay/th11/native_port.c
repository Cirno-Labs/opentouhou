#include "replay/harness/native.h"
#include "replay/th11/harness.h"
#include "replay/th11/native_state.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/main.h"
#include "th11/random.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <fcntl.h>
    #include <io.h>
#endif

typedef struct {
    VFS_SOURCE base;
    uint8_t *data;
    size_t size;
} M_ARCHIVE;

static const char *const m_Private[] = { "scoreth11.dat", "replay", "hint" };

static M_ARCHIVE *m_PendingArchive;

static bool m_InCalc;
static bool m_Ready;
static bool m_Seeded;
static uint64_t m_FrameTime;

static bool M_ContainsArchive(const VFS_SOURCE *source, const char *path);
static RESULT M_OpenArchive(
    VFS_SOURCE *source, const char *path, VFS_MODE mode, READER *reader);
static void M_ListArchive(
    const VFS_SOURCE *source, const char *dir,
    void (*visit)(void *user, const char *name), void *user);
static void M_CloseArchive(VFS_SOURCE *source);

static const VFS_SOURCE_FUNCS m_ArchiveFuncs = {
    .contains = M_ContainsArchive,
    .open = M_OpenArchive,
    .list = M_ListArchive,
    .close = M_CloseArchive,
};

static bool M_ContainsArchive(
    const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, "th11.dat") == 0;
}

static RESULT M_OpenArchive(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const reader)
{
    FAIL_IF(!M_ContainsArchive(source, path), "%s is not in stdin", path);
    const M_ARCHIVE *const archive = (const M_ARCHIVE *)source;
    Reader_OpenBuffer(reader, archive->data, archive->size, "th11.dat");
    return OK;
}

static void M_ListArchive(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    if (*dir == '\0') {
        visit(user, "th11.dat");
    }
}

static void M_CloseArchive(VFS_SOURCE *const source)
{
    M_ARCHIVE *const archive = (M_ARCHIVE *)source;
    Mem_Free(archive->data);
    Mem_Free(archive);
}

static RESULT M_ReadArchive(void)
{
    const char *const text = getenv("TH11_ARCHIVE_STDIN_SIZE");
    if (text == nullptr) {
        return OK;
    }
    size_t size = 0;
    FAIL_IF(*text == '\0', "TH11_ARCHIVE_STDIN_SIZE must be 1..256 MiB");
    for (const char *digit = text; *digit != '\0'; digit++) {
        FAIL_IF(
            *digit < '0' || *digit > '9',
            "TH11_ARCHIVE_STDIN_SIZE must be decimal bytes, 1..256 MiB");
        size = size * 10 + (size_t)(*digit - '0');
        FAIL_IF(
            size > 256u * 1024u * 1024u,
            "TH11_ARCHIVE_STDIN_SIZE exceeds 256 MiB");
    }
    FAIL_IF(size == 0, "TH11_ARCHIVE_STDIN_SIZE must be nonzero");
#ifdef _WIN32
    FAIL_IF(
        _setmode(_fileno(stdin), _O_BINARY) == -1,
        "cannot set TH11 archive stdin to binary mode");
#endif
    uint8_t *const data = Mem_Alloc(size);
    const size_t count = fread(data, 1, size, stdin);
    if (count != size || fgetc(stdin) != EOF || ferror(stdin) != 0) {
        Mem_Free(data);
        return FAIL("stdin does not hold the declared TH11 archive size");
    }
    m_PendingArchive = Mem_Alloc(sizeof(*m_PendingArchive));
    *m_PendingArchive = (M_ARCHIVE) {
        .base = { .funcs = &m_ArchiveFuncs, .name = "TH11 stdin archive" },
        .data = data,
        .size = size,
    };
    return OK;
}

static void M_Configure(void *const context)
{
    if (m_PendingArchive != nullptr) {
        Vfs_MountSource(Host_GetFiles(), "", &m_PendingArchive->base, 1);
        m_PendingArchive = nullptr;
    }
}

static void M_CalcStart(void *const arg, void *const data)
{
    m_InCalc = true;
}

static void M_CalcStop(void *const arg, void *const data)
{
    m_InCalc = false;
}

static bool M_Idle(void *const context)
{
    return m_Ready && Scene_IsOpen(SCENE_TITLE) && !Scene_IsSwitching();
}

static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->effect_rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.show_fps = false;
}

static void M_CalcEnd(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    if (m_InCalc && !Driver_Done(*driver)) {
        if (m_Ready) {
            Driver_EndCalc(*driver);
        } else {
            Driver_SkipCalc(*driver);
        }
    }
}

static void M_PrepareInput(
    void *const context, DRIVER *const driver, void *const input)
{
    BUTTONS_SAMPLE *const sample = input;
    // The retail frame clock begins one hour after boot.
    uint64_t time = UINT64_C(3600000000) + Host_GetWallClock() * 1000;
    Driver_RecordClock(driver, TH11_CLOCK_FRAME, time);
    Driver_Clock(driver, TH11_CLOCK_FRAME, &time);
    sample->frame_microseconds = time;
    m_FrameTime = time;
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    DRIVER **const hooked = context;
    *hooked = driver;
}

static void M_TitleStart(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    if (!m_Seeded) {
        size_t count;
        const START_VALUE *const starts = Driver_Starts(*driver, &count);
        const TH11_START start = Th11_Start(starts, count);
        Random_Seed(start.rng_seed);
        Random_SeedEffects(start.effect_rng_seed);
        m_Seeded = true;
        BUTTONS_SAMPLE sample = Buttons_DecodeWord(Driver_Buttons(*driver, 0));
        sample.frame_microseconds = m_FrameTime;
        Buttons_Latch(&sample);
    }
    m_Ready = true;
}

static bool M_InFrameLoop(void *const context)
{
    return !m_Ready;
}

int main(int argc, char **argv)
{
    if (!Result_Log(M_ReadArchive(), LOG_LEVEL_ERROR)) {
        return 2;
    }
    DRIVER *driver = nullptr;
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th11Harness,
            .context = &driver,
            .sample = Th11Native_Sample,
            .idle = M_Idle,
        },
        .game = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
        .configure = M_Configure,
        .prepare_input = M_PrepareInput,
        .hook = M_Hook,
        .in_frame_loop = M_InFrameLoop,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
        { TITLE_EVENT_START, M_TitleStart, &driver },
        { GAME_EVENT_CALC_START, M_CalcStart, nullptr },
        { GAME_EVENT_CALC_END, M_CalcStop, nullptr },
        { CHAIN_EVENT_CALC_END, M_CalcEnd, &driver },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        if (m_PendingArchive != nullptr) {
            M_CloseArchive(&m_PendingArchive->base);
        }
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    if (m_PendingArchive != nullptr) {
        M_CloseArchive(&m_PendingArchive->base);
        m_PendingArchive = nullptr;
    }
    return result;
}
