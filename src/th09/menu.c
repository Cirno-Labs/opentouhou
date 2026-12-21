#include "th09/menu.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/progress.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/strings.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <string.h>

// text.anm's scripts, numbered from 0x700.
#define M_HELP_SCRIPT 0x705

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

void Menu_StepSprites(void)
{
    if (m_Menu.sprites_started) {
        Anm_StepVms(m_Menu.sprites, MENU_SPRITE_COUNT);
    }
}

// Steps cursor by step through count entries, from the last to the first
// and back.
static int32_t M_Step(
    int32_t *const cursor, const int32_t count, const int32_t step)
{
    *cursor += step;
    if (*cursor < 0) {
        *cursor += count;
    }
    if (*cursor >= count) {
        *cursor -= count;
    }
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    return step;
}

int32_t Menu_MoveCursor(int32_t *const cursor, const int32_t count)
{
    if (count == 0) {
        return 0;
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_up)) {
        return M_Step(cursor, count, -1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_down)) {
        return M_Step(cursor, count, 1);
    }
    return 0;
}

int32_t Menu_MoveCursorLR(int32_t *const cursor, const int32_t count)
{
    if (count == 0) {
        return 0;
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_left)) {
        return M_Step(cursor, count, -1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_right)) {
        return M_Step(cursor, count, 1);
    }
    return 0;
}

int32_t Menu_MoveCursor4(
    const SIDE_ID side, int32_t *const cursor, const int32_t count)
{
    if (count == 0) {
        return 0;
    }
    static const struct {
        uint16_t mask;
        int32_t step;
    } directions[] = {
        { BUTTONS_MASK_left, -1 },
        { BUTTONS_MASK_right, 1 },
        { BUTTONS_MASK_up, -1 },
        { BUTTONS_MASK_down, 1 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(directions); i++) {
        if (Buttons_IsRepeated(side, directions[i].mask)) {
            return M_Step(cursor, count, directions[i].step);
        }
    }
    return 0;
}

void Menu_ShowChoice(
    const int32_t first, const int32_t count, const int32_t chosen)
{
    for (int32_t i = first; i < first + count; i++) {
        ANM_VM *const vm = &m_Menu.sprites[i];
        Anm_SetSprite(vm, vm->base_sprite + 1);
        vm->pending_interrupt = 8;
    }
    ANM_VM *const vm = &m_Menu.sprites[first + chosen];
    Anm_SetSprite(vm, vm->base_sprite);
    vm->pending_interrupt = 7;
}

void Menu_ShowEntryFrame(const int32_t frame, const int32_t index)
{
    ANM_VM *const vm = &m_Menu.sprites[index];
    Anm_SetSprite(vm, vm->base_sprite + frame * 2);
    vm->pending_interrupt = 7;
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

void Menu_PlayMusic(const int32_t id)
{
    const SOUND_PIECE *const piece = Sound_FindPiece(id);
    if (piece == nullptr) {
        return;
    }
    Sound_PlayMusic(piece->path);
    // The music room learns the song, unless the music is off or a
    // replay or the demo plays it.
    const bool watched = g_Session->run.in_replay || g_Session->run.in_demo;
    if (g_Settings->music != SETTINGS_MUSIC_OFF && !watched) {
        Progress_MarkBgmHeard(piece->heard);
    }
}

void Menu_Step(void)
{
    Menu_StepSprites();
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
