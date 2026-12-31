#include "core/host/null.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/host/requests.h"
#include "core/host/sdl/data.h"
#include "core/vfs.h"

#include <string.h>

static VFS *m_Files;
static VFS *m_UserFiles;

static VFS *M_Get(VFS **const files)
{
    if (*files == nullptr) {
        *files = Vfs_Create(&g_HeapAllocator);
    }
    return *files;
}

RESULT NullHost_OpenFiles(
    const char *const data_dir, const char *const user_dir)
{
    NullHost_CloseFiles();
    if (data_dir != nullptr) {
        MUST(SdlHost_MountData(M_Get(&m_Files), data_dir, nullptr));
    }
    if (user_dir != nullptr) {
        MUST(Vfs_MountDir(M_Get(&m_UserFiles), "", user_dir, 0, true));
    }
    return OK;
}

void NullHost_CloseFiles(void)
{
    if (m_Files != nullptr) {
        Vfs_Destroy(m_Files);
    }
    if (m_UserFiles != nullptr) {
        Vfs_Destroy(m_UserFiles);
    }
    m_Files = nullptr;
    m_UserFiles = nullptr;
}

static VFS *M_GetFiles(void)
{
    return M_Get(&m_Files);
}

static VFS *M_GetUserFiles(void)
{
    return M_Get(&m_UserFiles);
}

static uint64_t M_GetWallClock(void)
{
    return 0;
}

static int64_t M_GetDate(void)
{
    return 0;
}

static bool M_GetTickRate(float *const out)
{
    return false;
}

static struct {
    const INPUT_SCHEMA *schema;
    INPUT_STATE *input;
    HOST_REQUESTS requests;
} m_Devices;

void NullHost_SetInputSchema(const INPUT_SCHEMA *const schema)
{
    Input_Destroy(m_Devices.input);
    memset(&m_Devices, 0, sizeof(m_Devices));
    m_Devices.schema = schema;
    if (schema != nullptr) {
        m_Devices.input = Input_Create(schema, &g_HeapAllocator);
    }
}

void NullHost_EndTick(void)
{
    if (m_Devices.input != nullptr) {
        HostRequests_ApplyQueuedBindings(
            &m_Devices.requests, m_Devices.input, m_Devices.schema);
    }
}

static bool M_GetPadPress(INPUT_BINDING *const out)
{
    return false;
}

static bool M_IsPadButtonHeld(const int32_t player, const INPUT_BINDING button)
{
    return false;
}

static bool M_GetKeyPress(INPUT_BINDING *const out)
{
    return false;
}

static void M_GetDeviceInput(const INPUT_DEVICE device, void *const out)
{
    if (m_Devices.schema != nullptr) {
        memset(
            out, 0, m_Devices.schema->size * (size_t)m_Devices.schema->players);
    }
}

static size_t M_GetBindings(
    const int32_t player, const size_t action, INPUT_BINDING *const out,
    const size_t capacity)
{
    if (m_Devices.input == nullptr) {
        return 0;
    }
    ASSERT(player >= 0 && player < m_Devices.schema->players);
    return InputBindings_Get(
        Input_GetBindings(m_Devices.input), m_Devices.schema, player, action,
        out, capacity);
}

static void M_RequestBind(
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    ASSERT(
        m_Devices.schema == nullptr
        || (player >= 0 && player < m_Devices.schema->players));
    const HOST_REQUEST request = {
        .type = HOST_REQUEST_BIND,
        .action = action,
        .binding = binding,
        .player = player,
    };
    HostRequests_Queue(&m_Devices.requests, request);
}

static void M_RequestUnbind(
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    ASSERT(
        m_Devices.schema == nullptr
        || (player >= 0 && player < m_Devices.schema->players));
    const HOST_REQUEST request = {
        .type = HOST_REQUEST_UNBIND,
        .action = action,
        .binding = binding,
        .player = player,
    };
    HostRequests_Queue(&m_Devices.requests, request);
}

static void M_RequestResetPadBindings(void)
{
    HostRequests_Queue(
        &m_Devices.requests, (HOST_REQUEST) { .type = HOST_REQUEST_RESET_PAD });
}

static bool M_IsFullscreen(void)
{
    return false;
}

static void M_RequestFullscreen(const bool fullscreen)
{
}

static void M_RequestSaveSettings(void)
{
}

const HOST g_NullHost = {
    .get_files = M_GetFiles,
    .get_user_files = M_GetUserFiles,
    .get_wall_clock = M_GetWallClock,
    .get_date = M_GetDate,
    .get_tick_rate = M_GetTickRate,
    .get_device_input = M_GetDeviceInput,
    .get_bindings = M_GetBindings,
    .get_key_press = M_GetKeyPress,
    .get_pad_press = M_GetPadPress,
    .is_pad_button_held = M_IsPadButtonHeld,
    .is_fullscreen = M_IsFullscreen,
    .request_bind = M_RequestBind,
    .request_unbind = M_RequestUnbind,
    .request_reset_pad_bindings = M_RequestResetPadBindings,
    .request_fullscreen = M_RequestFullscreen,
    .request_save_settings = M_RequestSaveSettings,
};
