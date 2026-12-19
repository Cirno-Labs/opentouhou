#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th07/addresses.h"
#include "replay/th07/harness.h"
#include "replay/th07/retail_state.h"

#include "core/base/utils.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Hooks retail th07 1.00b for the retail backend, as th07retail.dll.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
typedef int(__attribute__((thiscall)) * M_RUN_CALC_CHAIN_FN)(void *chain);
typedef void(__attribute__((thiscall)) * M_ADD_STRING_FN)(
    void *text, void *pos, const char *string);
typedef int(__attribute__((fastcall)) * M_CALLBACK_FN)(void *arg);
typedef uint16_t(__attribute__((fastcall)) * M_READ_BUTTONS_FN)(void);
typedef RETAIL_PAD_BUTTONS *(__attribute__((fastcall)) * M_GET_PAD_BUTTONS_FN)(
    void);
#pragma GCC diagnostic pop

static const CLOCK_RANGE m_Pacing[] = {
    { RETAIL_RUN_FRAME, RETAIL_RUN_FRAME_SIZE },
    { RETAIL_MEASURE_REFRESH_RATE, RETAIL_MEASURE_REFRESH_RATE_SIZE },
};

static const char *const m_Private[] = { "score.dat", "replay" };

// Holds the title's MainMenu while its calc runs in the current calc.
static const RETAIL_MAIN_MENU *m_Menu;

// Holds the raw pad buttons that the key configuration reads.
static RETAIL_PAD_BUTTONS m_PadButtons;

static bool M_Idle(void *const context)
{
    if (RETAIL_APP_AT->cur_scene != RETAIL_SCENE_TITLE || m_Menu == nullptr) {
        return false;
    }
    return (m_Menu->state == RETAIL_MAIN_MENU_TITLE
            && m_Menu->sub_state == RETAIL_MAIN_MENU_TITLE_READY)
        || m_Menu->state == RETAIL_MAIN_MENU_REPLAYS;
}

static void M_Seed(void *const context)
{
    RETAIL_RNG_AT->seed = 0;
    RETAIL_RNG_AT->generated = 0;
}

static void M_RequestFullRepaint(void *const context)
{
    RETAIL_APP_AT->redraw_frames = RETAIL_REDRAW_FRAMES;
}

static uint32_t M_ReadHeld(void)
{
    return ((M_READ_BUTTONS_FN)RETAIL_READ_BUTTONS)();
}

static uint32_t M_ReadPad(void)
{
    const RETAIL_PAD_BUTTONS *const pad =
        ((M_GET_PAD_BUTTONS_FN)RETAIL_GET_PAD_BUTTONS)();
    uint32_t held = 0;
    for (uint32_t i = 0; i < RETAIL_PAD_ASSIGNABLE; i++) {
        if ((pad->buttons[i] & RETAIL_PAD_BUTTON_DOWN) != 0) {
            held |= 1u << i;
        }
    }
    return held;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
static uint16_t __attribute__((fastcall)) M_ReadButtons(void)
{
    return (uint16_t)Retail_Buttons(M_ReadHeld);
}

// Gives the original's binding UI the driver's raw pad buttons.
static RETAIL_PAD_BUTTONS *__attribute__((fastcall)) M_GetPadButtons(void)
{
    const uint32_t held = Retail_PadButtons(M_ReadPad);
    memset(&m_PadButtons, 0, sizeof(m_PadButtons));
    for (uint32_t i = 0; i < RETAIL_PAD_ASSIGNABLE; i++) {
        if ((held & (1u << i)) != 0) {
            m_PadButtons.buttons[i] = RETAIL_PAD_BUTTON_DOWN;
        }
    }
    return &m_PadButtons;
}

static int __attribute__((thiscall)) M_RunCalcChain(void *const chain)
{
    m_Menu = nullptr;
    Retail_StartCalc();
    const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    Retail_EndCalc();
    return result;
}

// Shows the driver's rate in place of the one that DrawFps formatted.
static void __attribute__((thiscall)) M_AddFps(
    void *const text, void *const pos, const char *const string)
{
    const FPS measured = {
        .available = string[0] != '\0',
        .rate = strtof(string, nullptr),
    };
    const FPS shown = Retail_Fps(measured);
    char buffer[32] = "";
    if (shown.available) {
        snprintf(buffer, sizeof(buffer), "%.02ffps", (double)shown.rate);
    }
    ((M_ADD_STRING_FN)RETAIL_ADD_STRING)(text, pos, buffer);
}

// Ends the calc's row when the chain restarts within the frame.
static int __attribute__((fastcall)) M_PlayOnUpdate2(void *const replay)
{
    const int result = ((M_CALLBACK_FN)RETAIL_PLAY_ON_UPDATE_2)(replay);
    if (result == RETAIL_CHAIN_RESTART) {
        Retail_RestartCalc();
    }
    return result;
}

// Keeps the MainMenu that the title's calc runs, for M_Idle.
static int __attribute__((fastcall)) M_MainMenuOnUpdate(void *const menu)
{
    m_Menu = menu;
    return ((M_CALLBACK_FN)RETAIL_MAIN_MENU_ON_UPDATE)(menu);
}
#pragma GCC diagnostic pop

static RESULT M_Hook(void *const context)
{
    MUST(Patch_Call(
        RETAIL_RUN_CALC_CHAIN_CALL, RETAIL_RUN_CALC_CHAIN,
        (uintptr_t)M_RunCalcChain));
    MUST(Patch_Value32(
        RETAIL_PLAY_ON_UPDATE_2_SITE, RETAIL_PLAY_ON_UPDATE_2,
        (uint32_t)(uintptr_t)M_PlayOnUpdate2));
    MUST(Patch_Value32(
        RETAIL_MAIN_MENU_ON_UPDATE_SITE, RETAIL_MAIN_MENU_ON_UPDATE,
        (uint32_t)(uintptr_t)M_MainMenuOnUpdate));
    MUST(Patch_CallsIn(
        RETAIL_APP_ON_UPDATE, RETAIL_APP_ON_UPDATE_SIZE, RETAIL_READ_BUTTONS,
        (uintptr_t)M_ReadButtons, 2));
    MUST(Patch_Call(
        RETAIL_GET_PAD_BUTTONS_CALL, RETAIL_GET_PAD_BUTTONS,
        (uintptr_t)M_GetPadButtons));
    return Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_ADD_STRING, (uintptr_t)M_AddFps);
}

// Holds th07.cfg: the shipped pad mapping, windowed, 32-bit color, no
// music or sound, no frame skip, full effects, shoot focusing and
// color-add emulation.
// The literal's terminating NUL is not part of the file.
static const char m_Config[] =
    // Pad buttons of shoot, bomb, focus, menu, up, down, left, right, skip.
    "\x00\x00\x01\x00\x02\x00\x04\x00\xff\xff"
    "\xff\xff\xff\xff\xff\xff\x03\x00\x00\x00"
    // Version 0x70002.
    "\x02\x00\x07\x00"
    // Pad thresholds x and y.
    "\x58\x02\x58\x02"
    // Lives, bombs, color, music, sound, difficulty, windowed, frame skip,
    // effects quality, the options cursor and shoot focusing.
    "\x02\x03\x00\x00\x00\x01\x01\x00\x02\x00\x01"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    // Flags.
    "\x01\x00\x00\x00";
static_assert(sizeof(m_Config) - 1 == 0x38);

static const STAGED_FILE m_Files[] = {
    { "th07.cfg", (const uint8_t *)m_Config, sizeof(m_Config) - 1 },
};

static const RETAIL_PORT m_Port = {
    .port = {
        .game = &g_Th07Harness,
        .sample = Th07Retail_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .request_full_repaint = M_RequestFullRepaint,
        .files = m_Files,
        .file_count = ARRAY_SIZE(m_Files),
    },
    .pacing = m_Pacing,
    .pacing_count = ARRAY_SIZE(m_Pacing),
    .private_paths = m_Private,
    .private_count = ARRAY_SIZE(m_Private),
    .hook = M_Hook,
};

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        Retail_Attach(&m_Port);
    } else if (reason == DLL_PROCESS_DETACH) {
        Retail_Detach();
    }
    return TRUE;
}
