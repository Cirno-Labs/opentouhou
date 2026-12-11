#include "th08/menu.h"

#include "th08/anm.h"
#include "th08/buttons.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/log.h"

#include <string.h>

// text.anm's scripts, numbered from 0x700.
#define M_HELP_SCRIPT 0x709
// Numbers the sprites of the characters that the selects show.
#define M_CHARACTER_SPRITES 0x6f
#define M_CHARACTER_SPRITES_END 0x83
#define M_TEAM_COUNT 4

// By shot, the sprites that show it: the portrait, the two characters,
// and the one in front, or -1 for none. A team shows both characters; a
// character alone shows itself in front of its partner.
static const int32_t m_ShotSprites[SHOT_TYPE_COUNT][4] = {
    { 0x77, 0x6f, 0x70, -1 }, { 0x78, 0x72, 0x71, -1 },
    { 0x79, 0x73, 0x74, -1 }, { 0x7a, 0x76, 0x75, -1 },
    { 0x7b, 0x6f, -1, 0x70 }, { 0x7c, 0x70, -1, 0x6f },
    { 0x7d, 0x72, -1, 0x71 }, { 0x7e, 0x71, -1, 0x72 },
    { 0x7f, 0x73, -1, 0x74 }, { 0x80, 0x74, -1, 0x73 },
    { 0x81, 0x76, -1, 0x75 }, { 0x82, 0x75, -1, 0x76 },
};

static MENU m_Menu;

const MENU *const g_Menu = &m_Menu;

static bool M_HasTexture(const ANM_VM *const vm)
{
    return vm->sprite_data != nullptr && vm->sprite_data->slot >= 0
        && Anm_GetTexture(vm->sprite_data->texture) != nullptr;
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
    for (int32_t i = 0; i < MENU_HELP_COUNT; i++) {
        Anm_ClearVm(&m_Menu.help_sprites[i]);
    }
    m_Menu.help = -1;
}

ANM_VM *Menu_GetSprite(const int32_t index)
{
    return &m_Menu.sprites[index];
}

void Menu_Interrupt(const int16_t interrupt)
{
    Anm_SendInterrupt(m_Menu.sprites, MENU_SPRITE_COUNT, interrupt);
}

void Menu_StartSprites(void)
{
    if (!m_Menu.sprites_started) {
        m_Menu.sprites_started = true;
        Anm_StartVmSeries(m_Menu.sprites, MENU_FIRST_SPRITE, MENU_SPRITE_COUNT);
    }
}

int32_t Menu_MoveCursor(int32_t *const cursor, const int32_t count)
{
    if (count == 0) {
        return 0;
    }
    int32_t moved;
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

int32_t Menu_MoveCursorLR(int32_t *const cursor, const int32_t count)
{
    if (count == 0) {
        return 0;
    }
    int32_t moved;
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        (*cursor)--;
        if (*cursor < 0) {
            *cursor += count;
        }
        moved = -1;
    } else if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        (*cursor)++;
        if (*cursor >= count) {
            *cursor -= count;
        }
        moved = 1;
    } else {
        return 0;
    }
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    return moved;
}

void Menu_SkipLocked(
    int32_t *const cursor, const int32_t count, const int32_t step,
    bool (*const open)(int32_t))
{
    for (int32_t i = 0; i < count && !open(*cursor); i++) {
        *cursor += step;
        if (*cursor >= count) {
            *cursor -= count;
        }
        if (*cursor < 0) {
            *cursor += count;
        }
    }
}

void Menu_ShowShot(const int32_t shot, const int32_t first, const bool show_all)
{
    const int32_t *const sprites = m_ShotSprites[shot];
    for (int32_t i = M_CHARACTER_SPRITES; i < M_CHARACTER_SPRITES_END; i++) {
        ANM_VM *const vm = &m_Menu.sprites[i];
        vm->visible = show_all;
        vm->pending_interrupt = 8;
        for (int32_t column = first; column < 3; column++) {
            if (sprites[column] == i) {
                vm->visible = true;
                vm->pending_interrupt = 9;
            }
        }
        if (sprites[3] == i) {
            vm->visible = true;
            vm->pending_interrupt = 0x17;
        }
    }
}

int32_t Menu_GetShotCount(void)
{
    return Progress_AllShotsHaveExtraOpen() ? SHOT_TYPE_COUNT : M_TEAM_COUNT;
}

void Menu_SetSprite(ANM_VM *const vm, const int32_t variant)
{
    Anm_SetSprite(vm, vm->base_sprite + variant);
}

void Menu_ShowChoice(
    const int32_t first, const int32_t count, const int32_t chosen)
{
    for (int32_t i = 0; i < count; i++) {
        Menu_SetSprite(&m_Menu.sprites[first + i], 1);
    }
    Menu_SetSprite(&m_Menu.sprites[first + chosen], 0);
}

void Menu_StartHelp(void)
{
    for (int32_t i = 0; i < MENU_HELP_COUNT; i++) {
        ANM_VM *const vm = &m_Menu.help_sprites[i];
        Anm_StartScript(vm, M_HELP_SCRIPT);
        Anm_SetSprite(vm, vm->sprite + i);
    }
    m_Menu.help = 0;
}

void Menu_RenderHelp(const STRING *const texts, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        Menu_RenderHelpText((int32_t)i, texts[i]);
    }
}

void Menu_RenderHelpText(const int32_t index, const STRING text)
{
    Result_Log(
        Anm_RenderTextCentered(
            &m_Menu.help_sprites[index], 0xfff0e0, 0x300000, "%s",
            g_Strings[text]),
        LOG_LEVEL_WARNING);
}

void Menu_ShowHelp(const int32_t index)
{
    m_Menu.help = index;
    m_Menu.help_sprites[index].pending_interrupt = 1;
}

void Menu_HideHelp(void)
{
    m_Menu.help = -1;
}

void Menu_InterruptHelp(const int16_t interrupt)
{
    if (m_Menu.help >= 0) {
        m_Menu.help_sprites[m_Menu.help].pending_interrupt = interrupt;
    }
}

void Menu_SetReturn(const MENU_RETURN to, const int32_t cursor)
{
    m_Menu.return_to = to;
    m_Menu.cursor = cursor;
}

void Menu_SetFromPractice(const bool from_practice)
{
    m_Menu.from_practice = from_practice;
}

void Menu_Step(void)
{
    if (m_Menu.sprites_started) {
        Anm_StepVms(m_Menu.sprites, MENU_SPRITE_COUNT);
    }
    if (m_Menu.help >= 0) {
        Anm_Step(&m_Menu.help_sprites[m_Menu.help]);
    }
}

void Menu_Draw(void)
{
    for (int32_t i = 0; i < MENU_SPRITE_COUNT; i++) {
        if (M_HasTexture(&m_Menu.sprites[i])) {
            ANM_VM vm = m_Menu.sprites[i];
            vm.pos = Vec3_Add(vm.pos, vm.pos_offset);
            const ANM_DRAW draw = M_ScreenDraw((uint32_t)i);
            if (vm.rotation.z != 0.0f) {
                Anm_Draw(&vm, &draw);
            } else {
                Anm_DrawUnrotated(&vm, &draw);
            }
        }
    }
    if (m_Menu.help >= 0) {
        const ANM_DRAW draw = M_ScreenDraw(MENU_SPRITE_COUNT);
        Anm_DrawUnrotated(&m_Menu.help_sprites[m_Menu.help], &draw);
    }
}
