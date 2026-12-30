#include "th11/menu.h"

#include "th11/game_time.h"

#include "core/base/memory.h"

#include <string.h>

#define M_LAYER 22

static MENU_CHOICES m_Choices;
const MENU_CHOICES *const g_MenuChoices = &m_Choices;

static MENU m_Menu;
const MENU *const g_Menu = &m_Menu;

static ANM_ID *m_Sprites;
static int32_t m_ScriptCount;

static MENU_CURSOR *M_GetCursor(const MENU_CURSOR_KIND cursor)
{
    if (cursor < 0 || cursor >= MENU_CURSOR_COUNT) {
        return nullptr;
    }
    return &m_Menu.cursors[cursor];
}

static bool M_IsScript(const int32_t script)
{
    return script >= 0 && script < m_ScriptCount;
}

static bool M_IsDisabled(const MENU_CURSOR *const cursor, const int32_t entry)
{
    for (int32_t i = 0; i < cursor->disabled_count; i++) {
        if (cursor->disabled[i] == entry) {
            return true;
        }
    }
    return false;
}

RESULT Menu_Init(void)
{
    Menu_Shutdown();
    const ANM_FILE *const file = Anm_GetFile(MENU_ANM_SLOT);
    FAIL_IF(file == nullptr, "title.anm is not loaded");
    m_ScriptCount = file->script_count;
    m_Sprites = Mem_AllocArrZ((size_t)m_ScriptCount, sizeof(ANM_ID));
    for (int32_t i = MENU_CURSOR_SECONDARY; i < MENU_CURSOR_COUNT; i++) {
        m_Menu.cursors[i].clamp = true;
    }
    return OK;
}

void Menu_Shutdown(void)
{
    for (int32_t i = 0; i < m_ScriptCount; i++) {
        Anm_Remove(&m_Sprites[i]);
    }
    Mem_Free(m_Sprites);
    m_Sprites = nullptr;
    m_ScriptCount = 0;
    memset(&m_Menu, 0, sizeof(m_Menu));
}

void Menu_BeginCalc(void)
{
    m_Menu.ran = false;
}

void Menu_SetScreen(const MENU_SCREEN screen)
{
    m_Menu.screen = screen;
    Menu_SetPhase(0);
}

void Menu_SetPhase(const int32_t phase)
{
    m_Menu.phase = phase;
    FrameTimer_Set(&m_Menu.timer, -1);
}

void Menu_SetTimer(const int32_t frame)
{
    FrameTimer_Set(&m_Menu.timer, frame);
}

void Menu_EndScreen(void)
{
    FrameTimer_Tick(&m_Menu.timer, GameTime_GetSpeed());
    m_Menu.ran = true;
}

void Menu_Spawn(const int32_t script)
{
    if (M_IsScript(script)) {
        m_Sprites[script] =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, MENU_ANM_SLOT, script, M_LAYER);
    }
}

bool Menu_IsShown(const int32_t script)
{
    return M_IsScript(script) && Anm_Find(m_Sprites[script]) != nullptr;
}

void Menu_Interrupt(const int32_t script, const int16_t interrupt)
{
    if (M_IsScript(script)) {
        Anm_Interrupt(m_Sprites[script], interrupt);
    }
}

void Menu_InterruptNow(const int32_t script, const int16_t interrupt)
{
    if (M_IsScript(script)) {
        Anm_InterruptNow(m_Sprites[script], interrupt);
    }
}

void Menu_Release(const int32_t script)
{
    if (M_IsScript(script)) {
        Anm_Interrupt(m_Sprites[script], 1);
        m_Sprites[script] = 0;
    }
}

ANM_VM *Menu_FindChild(const int32_t script, const int32_t child)
{
    const ANM_FILE *const file = Anm_GetFile(MENU_ANM_SLOT);
    if (!M_IsScript(script) || file == nullptr || child < 0
        || child >= file->script_count) {
        return nullptr;
    }
    for (ANM_VM *vm = Anm_Find(m_Sprites[script]); vm != nullptr;
         vm = vm->next_child) {
        if (vm->script == &file->scripts[child]) {
            return vm;
        }
    }
    return nullptr;
}

void Menu_SetCount(const MENU_CURSOR_KIND kind, const int32_t count)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor != nullptr) {
        cursor->count = count;
    }
}

void Menu_Select(const MENU_CURSOR_KIND kind, const int32_t entry)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor == nullptr) {
        return;
    }
    if (cursor->count > 0 && entry >= cursor->count) {
        cursor->selection = cursor->count - 1;
    } else if (cursor->count > 0 && entry < 0) {
        cursor->selection = 0;
    } else {
        cursor->selection = entry;
    }
}

void Menu_Disable(const MENU_CURSOR_KIND kind, const int32_t entry)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor != nullptr && cursor->disabled_count < MENU_CURSOR_DEPTH) {
        cursor->disabled[cursor->disabled_count++] = entry;
    }
}

void Menu_SetClamp(const MENU_CURSOR_KIND kind, const bool clamp)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor != nullptr) {
        cursor->clamp = clamp;
    }
}

void Menu_MoveCursorBy(const MENU_CURSOR_KIND kind, const int32_t delta)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor == nullptr || cursor->count <= 0) {
        return;
    }
    // More attempts than excluded entries either find an enabled entry or
    // repeat a blocked cycle, including a clamped end or a zero step.
    for (int32_t step = 0; step <= cursor->disabled_count; step++) {
        const uint32_t bits = (uint32_t)cursor->selection + (uint32_t)delta;
        int32_t selection;
        memcpy(&selection, &bits, sizeof(selection));
        if (!cursor->clamp) {
            selection %= cursor->count;
            if (selection < 0) {
                selection += cursor->count;
            }
        } else if (selection >= cursor->count) {
            selection = cursor->count - 1;
        } else if (selection < 0) {
            selection = 0;
        }
        cursor->selection = selection;
        if (!M_IsDisabled(cursor, selection)) {
            return;
        }
    }
}

void Menu_Push(const MENU_CURSOR_KIND kind)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor == nullptr) {
        return;
    }
    cursor->way_back_selection[cursor->depth] = cursor->selection;
    cursor->way_back_count[cursor->depth] = cursor->count;
    cursor->depth++;
    if (cursor->depth >= MENU_CURSOR_DEPTH) {
        cursor->depth = MENU_CURSOR_DEPTH - 1;
    }
    cursor->disabled_count = 0;
}

void Menu_Pop(const MENU_CURSOR_KIND kind)
{
    MENU_CURSOR *const cursor = M_GetCursor(kind);
    if (cursor == nullptr) {
        return;
    }
    cursor->depth--;
    if (cursor->depth < 0) {
        cursor->depth = 0;
    }
    cursor->selection = cursor->way_back_selection[cursor->depth];
    cursor->count = cursor->way_back_count[cursor->depth];
    cursor->disabled_count = 0;
}

void Menu_ResetChoices(void)
{
    memset(&m_Choices, 0, sizeof(m_Choices));
    m_Choices.difficulty = 1;
    m_Choices.preferred_difficulty = 1;
}

void Menu_SetChoices(const MENU_CHOICES *const choices)
{
    m_Choices = *choices;
}
