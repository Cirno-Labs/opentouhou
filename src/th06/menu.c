#include "th06/menu.h"

#include "th06/anm.h"
#include "th06/buttons.h"
#include "th06/sound.h"

#include "core/base/color.h"

#include <string.h>

#define M_DRAWN_SPRITE_COUNT 0x62

static MENU m_Menu;

const MENU *const g_Menu = &m_Menu;

static bool M_HasTexture(const ANM_VM *const vm)
{
    return vm->sprite_data != nullptr && vm->sprite_data->slot >= 0
        && Anm_GetTexture(vm->sprite_data->slot) != nullptr;
}

static ANM_DRAW M_ScreenDraw(const uint32_t part)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    draw.part = part;
    return draw;
}

void Menu_Clear(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    for (int32_t i = 0; i < MENU_SPRITE_COUNT; i++) {
        Anm_ClearVm(&m_Menu.sprites[i]);
    }
}

ANM_VM *Menu_GetSprite(const int32_t index)
{
    return &m_Menu.sprites[index];
}

void Menu_Interrupt(const int16_t interrupt)
{
    for (int32_t i = 0; i < MENU_SPRITE_COUNT; i++) {
        m_Menu.sprites[i].pending_interrupt = interrupt;
    }
}

void Menu_StartSprites(
    const int32_t first_vm, const int32_t first_script, const int32_t count,
    const bool colored)
{
    for (int32_t i = 0; i < count; i++) {
        ANM_VM *const vm = &m_Menu.sprites[first_vm + i];
        Anm_StartScriptAtOrigin(vm, first_script + i);
        vm->shown = false;
        if (colored) {
            vm->color_op = true;
            vm->color = COLOR_WHITE;
            vm->pos_offset = (VEC3) {};
        }
        vm->base_sprite = vm->sprite;
        vm->z_write_off = true;
    }
}

// Up takes precedence over down.
int32_t Menu_MoveCursor(int32_t *const cursor, const int32_t count)
{
    int32_t moved = 0;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        (*cursor)--;
        moved = -1;
    } else if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        (*cursor)++;
        moved = 1;
    } else {
        return 0;
    }
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    if (*cursor < 0) {
        *cursor = count - 1;
    }
    if (*cursor >= count) {
        *cursor = 0;
    }
    return moved;
}

// The highlights take the original's path for its default color add
// emulation: precolored sprites in white instead of tints.
void Menu_ShowEntry(
    ANM_VM *const vm, const int32_t index, const int32_t cursor,
    const uint32_t selected_color, const uint32_t color,
    const int32_t sprite_offset)
{
    if (index == cursor) {
        Anm_SetSprite(vm, vm->base_sprite + sprite_offset);
        vm->color = (selected_color & 0xff000000) | 0xffffff;
        vm->pos_offset = (VEC3) { -4.0f, -4.0f, 0.0f };
    } else {
        Anm_SetSprite(vm, vm->base_sprite);
        vm->color = (color & 0xff000000) | 0xffffff;
        vm->pos_offset = (VEC3) {};
    }
}

void Menu_SetReturn(const MENU_RETURN to, const int32_t cursor)
{
    m_Menu.return_to = to;
    m_Menu.cursor = cursor;
}

void Menu_Step(void)
{
    for (int32_t i = 0; i < MENU_SPRITE_COUNT; i++) {
        if (M_HasTexture(&m_Menu.sprites[i])) {
            Anm_Step(&m_Menu.sprites[i]);
        }
    }
}

void Menu_Draw(void)
{
    for (int32_t i = 0; i < M_DRAWN_SPRITE_COUNT; i++) {
        if (M_HasTexture(&m_Menu.sprites[i])) {
            ANM_VM vm = m_Menu.sprites[i];
            vm.pos = Vec3_Add(vm.pos, vm.pos_offset);
            const ANM_DRAW draw = M_ScreenDraw((uint32_t)i);
            Anm_Draw(&vm, &draw);
        }
    }
}
