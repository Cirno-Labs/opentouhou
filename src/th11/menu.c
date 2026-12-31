#include "th11/menu.h"

#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/game_time.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"

#include <string.h>

#define M_LAYER 22

static const char m_NameKeys[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-=.,!?@:;[]"
    "()_/{}|~^#$%&*   ";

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
    MenuCursor_Select(M_GetCursor(kind), entry);
}

void MenuCursor_Select(MENU_CURSOR *const cursor, const int32_t entry)
{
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
    MenuCursor_Disable(M_GetCursor(kind), entry);
}

void MenuCursor_Disable(MENU_CURSOR *const cursor, const int32_t entry)
{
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
    MenuCursor_MoveBy(M_GetCursor(kind), delta);
}

void MenuCursor_MoveBy(MENU_CURSOR *const cursor, const int32_t delta)
{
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
    MenuCursor_Push(M_GetCursor(kind));
}

void MenuCursor_Push(MENU_CURSOR *const cursor)
{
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
    MenuCursor_Pop(M_GetCursor(kind));
}

void MenuCursor_Pop(MENU_CURSOR *const cursor)
{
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

void MenuName_Set(
    MENU_NAME *const name, MENU_CURSOR *const keyboard,
    const uint8_t *const value)
{
    memcpy(name->name, value, MENU_NAME_LENGTH);
    name->name[MENU_NAME_LENGTH] = 0;
    name->cursor = MENU_NAME_LENGTH;
    while (name->cursor > 0 && name->name[name->cursor - 1] == ' ') {
        name->cursor--;
    }
    keyboard->count = MENU_NAME_CELL_COUNT;
    keyboard->clamp = false;
    keyboard->disabled_count = 0;
    MenuCursor_Select(keyboard, name->cursor == 0 ? 0 : MENU_NAME_END);
}

bool MenuName_Move(MENU_CURSOR *const keyboard)
{
    const int32_t previous = keyboard->selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        MenuCursor_MoveBy(keyboard, -13);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        MenuCursor_MoveBy(keyboard, 13);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        MenuCursor_MoveBy(keyboard, keyboard->selection % 13 != 0 ? -1 : 12);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        MenuCursor_MoveBy(keyboard, keyboard->selection % 13 != 12 ? 1 : -12);
    }
    return previous != keyboard->selection;
}

void MenuName_Type(MENU_NAME *const name, MENU_CURSOR *const keyboard)
{
    ASSERT(keyboard->selection >= 0 && keyboard->selection <= MENU_NAME_SPACE);
    const uint8_t value = (uint8_t)m_NameKeys[keyboard->selection];
    if (name->cursor < MENU_NAME_LENGTH) {
        name->name[name->cursor++] = value;
        if (name->cursor == MENU_NAME_LENGTH) {
            MenuCursor_Select(keyboard, MENU_NAME_END);
        }
    } else {
        name->name[MENU_NAME_LENGTH - 1] = value;
    }
}

void MenuName_Erase(MENU_NAME *const name)
{
    ASSERT(name->cursor > 0);
    name->name[--name->cursor] = ' ';
}

void MenuName_Draw(
    const MENU_NAME *const name, const MENU_CURSOR *const keyboard,
    const VEC3 name_pos, const VEC3 grid_pos)
{
    Ascii_AddString(name_pos, (const char *)name->name);
    VEC3 cursor = name_pos;
    const int32_t column =
        name->cursor == MENU_NAME_LENGTH ? MENU_NAME_LENGTH - 1 : name->cursor;
    cursor.x += (float)(column * 9);
    Ascii_SetColor(COLOR_ARGB(255, 255, 255, 0));
    Ascii_AddString(cursor, "_");
    for (int32_t key = 0; key < MENU_NAME_CELL_COUNT; key++) {
        uint8_t glyph;
        if (key < MENU_NAME_SPACE) {
            glyph = (uint8_t)m_NameKeys[key];
        } else {
            glyph = 0x81;
            if (key != MENU_NAME_SPACE) {
                glyph = key == MENU_NAME_BACK ? 0x7f : 0x80;
            }
        }
        const char text[] = { (char)glyph, 0 };
        Ascii_SetColor(key == keyboard->selection ? 0xffffff00 : 0xff808080);
        Ascii_AddString(
            (VEC3) {
                grid_pos.x + (float)(key % 13 * 18),
                grid_pos.y + (float)(key / 13 * 16),
                grid_pos.z,
            },
            text);
    }
    Ascii_SetColor(COLOR_WHITE);
}
