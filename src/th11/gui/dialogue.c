#include "th11/gui/dialogue.h"

#include "th11/buttons.h"
#include "th11/engine_config.h"
#include "th11/game_time.h"
#include "th11/player/movement.h"
#include "th11/progress.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/string.h"

#include <stdlib.h>
#include <string.h>

#define M_LAYER 22
#define M_SKIP 1u
#define M_NARRATOR_FONT 2u

static const uint32_t m_Colors[3] = { 0xf8f08f, 0x8088ff, 0xd8d8d8 };
static const int32_t m_TitleScripts[8] = { 9, 9, 9, 10, 14, 18, 19, 9 };
static const int32_t m_BossSprites[8][3] = {
    { 0x10, 0x18, 0x21 }, { 0x10, 0x18, 0x21 }, { 8, 0x10, 0x19 },
    { 8, 0x11, 0x1a },    { 0x12, 0x1b, 0x24 }, { 0x10, 0x19, 0x22 },
    { 0x1d, 0x26, 0x2f }, { 0xd, 0x19, 0x25 },
};

static const int32_t m_Stage6MidbossSprites[3] = { 0x3c, 0x44, 0x4c };
static const int32_t m_ExtraMidbossSprites[3] = { 0x35, 0x3d, 0x45 };
static const int32_t m_ExtraHighSprites[3] = { 0x29, 0x31, 0x39 };
static const int32_t m_PlayerSprites[2][3] = {
    { 0x40, 0x48, 0x50 },
    { 0x4d, 0x55, 0x5d },
};

static int32_t M_Add(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left + (uint32_t)right);
}

static int32_t M_Multiply(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left * (uint32_t)right);
}

static ANM_VM *M_GetRequiredVm(ANM_ID *const id)
{
    ANM_VM *const vm = Anm_Find(*id);
    if (vm == nullptr) {
        *id = 0;
    }
    ASSERT(vm != nullptr);
    return vm;
}

static ANM_VM *M_GetChild(ANM_ID *const id, const int32_t script)
{
    ANM_VM *vm = Anm_Find(*id);
    if (vm == nullptr) {
        *id = 0;
        return nullptr;
    }
    for (; vm != nullptr; vm = vm->next_child) {
        if (vm->script_index == (int16_t)script) {
            return vm;
        }
    }
    return nullptr;
}

static void M_RenderText(
    GUI_MSG *const msg, ANM_ID *const id, const int32_t x, const int32_t font,
    const int32_t spacing, const char *const text)
{
    ANM_VM *const vm = M_GetRequiredVm(id);
    Result_Log(
        Anm_RenderText(
            vm, ANM_TEXT_LEFT, x, msg->colors[msg->speaker], 0,
            (ANM_TEXT_FONT)font, spacing, text),
        LOG_LEVEL_WARNING);
}

static void M_Place(const ANM_ID id, const VEC3 pos)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm == nullptr) {
        return;
    }
    vm->pos_offset = pos;
    if (vm->prev_child == nullptr) {
        for (ANM_VM *child = vm->next_child; child != nullptr;
             child = child->next_child) {
            child->pos_offset = pos;
        }
    }
}

static void M_Focus(GUI_MSG *const msg, const GUI_MSG_SIDE speaker)
{
    if (speaker == GUI_MSG_SIDE_NARRATOR) {
        Anm_Interrupt(msg->opponent, 8);
        Anm_Interrupt(msg->player, 8);
        Anm_Interrupt(msg->panel, 8);
    } else {
        Anm_Interrupt(
            speaker == GUI_MSG_SIDE_PLAYER ? msg->opponent : msg->player, 3);
        Anm_Interrupt(
            speaker == GUI_MSG_SIDE_PLAYER ? msg->player : msg->opponent, 2);
        Anm_Interrupt(msg->panel, speaker == GUI_MSG_SIDE_PLAYER ? 2 : 3);
    }
    msg->speaker = speaker;
    // The engine config may have the boss's lines start where the player's do.
    const bool boss_left = speaker == GUI_MSG_SIDE_BOSS
        && g_EngineConfig->gui_layout.enemy_lines_left;
    const VEC3 place =
        msg->positions[boss_left ? GUI_MSG_SIDE_PLAYER : speaker];
    for (int32_t i = 0; i < 2; i++) {
        M_Place(msg->lines[i], place);
    }
    for (int32_t i = 0; i < 2; i++) {
        M_GetRequiredVm(&msg->lines[i])->origin.y = 0;
    }
    for (int32_t i = 0; i < 2; i++) {
        M_Place(msg->annotations[i], place);
    }
    for (int32_t i = 0; i < 2; i++) {
        M_GetRequiredVm(&msg->annotations[i])->origin.y = 0;
    }
    if (speaker == GUI_MSG_SIDE_NARRATOR) {
        msg->flags |= M_NARRATOR_FONT;
    } else {
        msg->flags &= ~M_NARRATOR_FONT;
    }
    msg->line = 0;
    msg->initialized = false;
}

// Draws translated dialogue's ruby form, "|\tbefore\t,\tbase\t,ruby",
// over the current line. Returns false for text in another form.
static bool M_RenderRuby(GUI_MSG *const msg, const char *const text)
{
    if (text[0] != '|' || text[1] != '\t') {
        return false;
    }
    const char *const start = text + 2;
    const char *const before_end = strstr(start, "\t,\t");
    if (before_end == nullptr) {
        return false;
    }
    const char *const base = before_end + 3;
    const char *const base_end = strstr(base, "\t,");
    if (base_end == nullptr) {
        return false;
    }
    char *const before = Str_Format("%.*s", (int)(before_end - start), start);
    char *const word = Str_Format("%.*s", (int)(base_end - base), base);
    ANM_VM *const vm = M_GetRequiredVm(&msg->annotations[msg->line]);
    Result_Log(
        Anm_RenderRuby(
            vm, msg->colors[msg->speaker], before, word, base_end + 2),
        LOG_LEVEL_WARNING);
    Mem_Free(before);
    Mem_Free(word);
    return true;
}

static void M_ClearText(GUI_MSG *const msg)
{
    Anm_Interrupt(msg->lines[0], 3);
    Anm_Interrupt(msg->lines[1], 3);
    Anm_Interrupt(msg->annotations[0], 3);
    Anm_Interrupt(msg->annotations[1], 3);
}

static void M_RenderNextText(GUI_MSG *const msg, const char *text)
{
    const int32_t font = (int32_t)((msg->flags >> 1) & 1u);
    if (msg->line == 0 && !msg->initialized) {
        M_RenderText(msg, &msg->lines[0], 0, font, 0, " ");
        M_RenderText(msg, &msg->lines[1], 0, font, 0, " ");
        M_RenderText(msg, &msg->annotations[0], 0, font, 1, " ");
        M_RenderText(msg, &msg->annotations[1], 0, font, 1, " ");
        msg->initialized = true;
        M_ClearText(msg);
    }
    if (M_RenderRuby(msg, text)) {
        Anm_Interrupt(msg->annotations[msg->line], 2);
    } else if (text[0] == '|') {
        const int32_t x = atoi(text + 1);
        const char *const comma = strchr(text + 1, ',');
        ASSERT(comma != nullptr);
        const int32_t spacing = atoi(comma + 1);
        const char *const second = strchr(comma + 1, ',');
        ASSERT(second != nullptr);
        M_RenderText(
            msg, &msg->annotations[msg->line], x, 2, spacing, second + 1);
        Anm_Interrupt(msg->annotations[msg->line], 2);
    } else {
        M_RenderText(msg, &msg->lines[msg->line], 0, font, 0, text);
        Anm_Interrupt(msg->lines[msg->line], 2);
        if (msg->line == 0) {
            msg->line = 1;
        } else {
            msg->line = 0;
            msg->initialized = false;
        }
    }
}

static void M_SetPlayerFace(GUI_MSG *const msg, const int32_t value)
{
    const int32_t character = g_Session->run.character;
    for (int32_t i = 0; i < 3; i++) {
        ANM_VM *const child =
            M_GetChild(&msg->player, 0x27 + character * 0x14 + i * 4);
        if (child != nullptr) {
            Anm_SetSprite(child, M_Add(value, m_PlayerSprites[character][i]));
        }
    }
}

static void M_SetBossFace(GUI *const gui, const int32_t value)
{
    GUI_MSG *const msg = &gui->msg;
    const int32_t stage = g_Session->run.stage;
    const int32_t *sprites = m_BossSprites[stage];
    int32_t child = 0x28;
    if (stage == STAGE_5) {
        child = 0x29;
    } else if (stage == STAGE_6) {
        if (msg->index == 2) {
            child = 0x29;
            sprites = m_Stage6MidbossSprites;
        } else {
            child = 0x2a;
        }
    } else if (stage == STAGE_EXTRA) {
        if (msg->index == 2) {
            sprites = m_ExtraMidbossSprites;
        } else if (value >= 12) {
            sprites = m_ExtraHighSprites;
        }
    }
    child += g_Session->run.character * 0x14;
    ASSERT(Anm_GetFile(gui->enemy_anm_slot) != nullptr);
    for (int32_t i = 0; i < 3; i++) {
        ANM_VM *const vm = M_GetChild(&msg->opponent, child + i * 4);
        if (vm != nullptr) {
            Anm_SetSpriteFrom(
                vm, gui->enemy_anm_slot, M_Add(value, sprites[i]));
        }
    }
}

static int32_t M_GetFinalBonus(void)
{
    const int32_t lives = g_Session->player.lives;
    const int32_t power = g_Session->player.power;
    switch (g_Session->run.difficulty) {
    case DIFFICULTY_EASY:
        return M_Multiply(M_Add(M_Multiply(lives, 200), power), 100000);
    case DIFFICULTY_NORMAL:
        return M_Add(M_Multiply(lives, 25000000), M_Multiply(power, 150000));
    case DIFFICULTY_HARD:
        return M_Multiply(M_Add(M_Multiply(lives, 175), power), 200000);
    case DIFFICULTY_LUNATIC:
        return M_Add(M_Multiply(lives, 40000000), M_Multiply(power, 300000));
    case DIFFICULTY_EXTRA:
        return M_Multiply(M_Add(M_Multiply(lives, 100), power), 400000);
    default:
        ASSERT(false);
        return 0;
    }
}

static void M_ClearStage(GUI *const gui)
{
    Gui_BeginStageClear();
    Hook_Call(GUI_EVENT_STAGE_CLEAR_PLAYER, nullptr);
    if (!g_Session->run.in_replay
        && g_Session->run.difficulty != DIFFICULTY_EXTRA) {
        Progress_MarkStageCleared(
            g_Session->run.character, g_Session->run.partner,
            g_Session->run.difficulty, g_Session->run.stage);
    }
    if (g_Session->run.practice) {
        Hook_Call(GUI_EVENT_CLEAR_MENU, nullptr);
        return;
    }
    if (g_Session->run.in_replay && gui->replay_practice) {
        Hook_Call(GUI_EVENT_CONTINUE, nullptr);
        return;
    }
    const int32_t points = g_Session->point.value / 100;
    const int32_t rounded = points - points % 10;
    if (g_Session->run.stage == STAGE_6) {
        gui->flags |= GUI_FLAG_NO_EXTENDS;
        Session_AddPoints(M_Multiply(rounded, 1000));
        const int32_t bonus = M_GetFinalBonus();
        Session_AddPoints(bonus);
        gui->clear_bonus = M_Add(gui->clear_bonus, bonus);
        if (!g_Session->run.in_replay) {
            gui->flags |= GUI_FLAG_ENDING;
            gui->clear_frames = 0;
            Progress_CountClear(
                g_Session->run.character, g_Session->run.partner,
                g_Session->run.difficulty);
        } else {
            Hook_Call(GUI_EVENT_CONTINUE, nullptr);
        }
    } else if (g_Session->run.stage == STAGE_EXTRA) {
        gui->flags |= GUI_FLAG_NO_EXTENDS;
        Session_AddPoints(M_Multiply(rounded, 1000));
        Session_AddPoints(M_Multiply(g_Session->player.lives, 40000000));
        Session_AddPoints(M_Multiply(g_Session->player.power, 400000));
        if (!g_Session->run.in_replay) {
            Hook_Call(GUI_EVENT_CLEAR_MENU, nullptr);
            Progress_CountClear(
                g_Session->run.character, g_Session->run.partner,
                g_Session->run.difficulty);
        } else {
            Hook_Call(GUI_EVENT_CONTINUE, nullptr);
        }
    } else {
        Hook_Call(GUI_EVENT_NEXT_STAGE, nullptr);
        Session_AdvanceStage();
    }
}

RESULT Gui_BeginMsg(GUI *const gui, const int32_t index)
{
    FAIL_IF(
        index < 0 || index >= gui->msg.file.count, "invalid dialogue script %d",
        index);
    FAIL_IF(Anm_GetFile(0) == nullptr, "dialogue text animation is missing");
    Gui_EndMsg(gui);
    GUI_MSG *const msg = &gui->msg;
    msg->index = 0;
    msg->pc = 0;
    FrameTimer_Reset(&msg->elapsed);
    FrameTimer_Reset(&msg->timer);
    FrameTimer_Reset(&msg->wait);
    for (int32_t i = 0; i < 2; i++) {
        msg->lines[i] = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, 0, i, M_LAYER);
    }
    for (int32_t i = 0; i < 2; i++) {
        ANM_VM *const vm = M_GetRequiredVm(&msg->lines[i]);
        vm->font_width = 16;
        vm->font_height = 16;
    }
    for (int32_t i = 0; i < 2; i++) {
        msg->annotations[i] =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, 0, i + 2, M_LAYER);
    }
    for (int32_t i = 0; i < 2; i++) {
        ANM_VM *const vm = M_GetRequiredVm(&msg->annotations[i]);
        vm->font_width = 16;
        vm->font_height = 16;
    }
    for (int32_t i = 0; i < 3; i++) {
        msg->positions[i] = (VEC3) { 8, 0, 0 };
        msg->colors[i] = m_Colors[i];
    }
    Hook_Call(GUI_EVENT_MSG_START, nullptr);
    msg->script = &msg->file.scripts[index];
    msg->index = index;
    Gui_SetProgress(index + 1);
    return OK;
}

void Gui_EndMsg(GUI *const gui)
{
    GUI_MSG *const msg = &gui->msg;
    Anm_Remove(&msg->player);
    Anm_Remove(&msg->opponent);
    Anm_Remove(&msg->panel);
    Anm_Remove(&msg->lines[0]);
    Anm_Remove(&msg->lines[1]);
    Anm_Remove(&msg->annotations[0]);
    Anm_Remove(&msg->annotations[1]);
    Anm_Remove(&msg->boss_title);
    msg->script = nullptr;
    msg->delay = 0;
    msg->flags = 0;
    msg->line = 0;
    msg->initialized = false;
    msg->speaker = GUI_MSG_SIDE_PLAYER;
}

bool Gui_RunMsg(GUI *const gui)
{
    GUI_MSG *const msg = &gui->msg;
    ASSERT(msg->script != nullptr);
    if (msg->delay > 0) {
        msg->delay--;
    }
    if ((msg->flags & M_SKIP) != 0
        && (g_PlayButtons->word & BUTTONS_MASK_skip) != 0) {
        FrameTimer_Set(&msg->timer, msg->script->instrs[msg->pc].time);
    }
    while (true) {
        ASSERT(msg->pc >= 0 && msg->pc < msg->script->count);
        const GUI_MSG_INSTR *const instr = &msg->script->instrs[msg->pc];
        if (msg->timer.current < instr->time) {
            break;
        }
        switch (instr->opcode) {
        case GUI_MSG_OP_END:
            Gui_SetProgress(0);
            return true;
        case GUI_MSG_OP_SHOW_PLAYER:
            msg->player = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT,
                g_Session->run.character == CHARACTER_REIMU ? 0x33 : 0x47,
                M_LAYER);
            break;
        case GUI_MSG_OP_SHOW_BOSS: {
            int32_t script = 0x34;
            if (g_Session->run.stage == STAGE_5
                || (g_Session->run.stage == STAGE_6 && msg->index == 2)) {
                script = 0x35;
            } else if (g_Session->run.stage == STAGE_6) {
                script = 0x36;
            }
            script += g_Session->run.character * 0x14;
            msg->opponent = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, script, M_LAYER);
            break;
        }
        case GUI_MSG_OP_SHOW_TEXT_BOX:
            msg->panel =
                Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 0x2d, M_LAYER);
            break;
        case GUI_MSG_OP_HIDE_PLAYER:
            Anm_Interrupt(msg->player, 1);
            msg->player = 0;
            break;
        case GUI_MSG_OP_HIDE_BOSS:
            Anm_Interrupt(msg->opponent, 1);
            msg->opponent = 0;
            Anm_Interrupt(msg->boss_title, 1);
            break;
        case GUI_MSG_OP_HIDE_TEXT_BOX:
            Anm_Interrupt(msg->panel, 1);
            Anm_Interrupt(msg->lines[0], 1);
            Anm_Interrupt(msg->lines[1], 1);
            Anm_Interrupt(msg->annotations[0], 1);
            Anm_Interrupt(msg->annotations[1], 1);
            break;
        case GUI_MSG_OP_FOCUS_PLAYER:
            M_Focus(msg, GUI_MSG_SIDE_PLAYER);
            break;
        case GUI_MSG_OP_FOCUS_BOSS:
            M_Focus(msg, GUI_MSG_SIDE_BOSS);
            break;
        case GUI_MSG_OP_FOCUS_NARRATOR:
            M_Focus(msg, GUI_MSG_SIDE_NARRATOR);
            break;
        case GUI_MSG_OP_SKIPPABLE:
            msg->flags = (msg->flags & ~M_SKIP) | ((uint32_t)instr->value & 1u);
            break;
        case GUI_MSG_OP_WAIT:
            if (msg->wait.current <= 0) {
                FrameTimer_Set(&msg->wait, instr->value);
            }
            FrameTimer_Advance(&msg->wait, -1, GameTime_GetSpeed());
            if ((g_PlayButtons->pressed & BUTTONS_MASK_ok) == 0
                && msg->wait.current > 0) {
                if ((msg->flags & M_SKIP) == 0
                    || (g_PlayButtons->word & BUTTONS_MASK_skip) == 0) {
                    return false;
                }
            } else {
                Sound_PlayEffect(0);
            }
            FrameTimer_Set(&msg->wait, 0);
            msg->line = 0;
            msg->initialized = false;
            break;
        case GUI_MSG_OP_RELEASE_TIMELINE:
            msg->delay = 1;
            break;
        case GUI_MSG_OP_PLAYER_FACE:
            M_SetPlayerFace(msg, instr->value);
            break;
        case GUI_MSG_OP_BOSS_FACE:
            M_SetBossFace(gui, instr->value);
            break;
        case GUI_MSG_OP_FIRST_LINE:
        case GUI_MSG_OP_SECOND_LINE: {
            const int32_t index =
                instr->opcode == GUI_MSG_OP_FIRST_LINE ? 0 : 1;
            M_RenderText(
                msg, &msg->lines[index], 0, (int32_t)((msg->flags >> 1) & 1u),
                0, instr->text);
            Anm_Interrupt(msg->lines[index], 2);
            break;
        }
        case GUI_MSG_OP_TEXT:
            M_RenderNextText(msg, instr->text);
            break;
        case GUI_MSG_OP_CLEAR_TEXT:
            M_ClearText(msg);
            break;
        case GUI_MSG_OP_BOSS_MUSIC:
            Sound_PlayPreparedMusic(1);
            Progress_MarkBgmHeard(Session_GetRoute()->bgm[1]);
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 2, M_LAYER);
            break;
        case GUI_MSG_OP_BOSS_TITLE:
            ASSERT(Anm_GetFile(gui->enemy_anm_slot) != nullptr);
            msg->boss_title = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, gui->enemy_anm_slot,
                m_TitleScripts[g_Session->run.stage], M_LAYER);
            break;
        case GUI_MSG_OP_STAGE_CLEAR:
            M_ClearStage(gui);
            break;
        case GUI_MSG_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(g_Session->run.stage == STAGE_6 ? 8.0f : 2.0f);
            break;
        case GUI_MSG_OP_DIM_PLAYER:
            Anm_Interrupt(msg->player, 7);
            break;
        case GUI_MSG_OP_DIM_BOSS:
            Anm_Interrupt(msg->opponent, 7);
            break;
        case GUI_MSG_OP_TEXT_OFFSET:
            for (int32_t i = 0; i < 2; i++) {
                M_GetRequiredVm(&msg->lines[i])->origin.y = (float)instr->value;
            }
            for (int32_t i = 0; i < 2; i++) {
                M_GetRequiredVm(&msg->annotations[i])->origin.y =
                    (float)instr->value;
            }
            break;
        case GUI_MSG_OP_NARRATOR_FONT:
            msg->flags |= M_NARRATOR_FONT;
            break;
        default:
            break;
        }
        msg->pc++;
    }
    FrameTimer_Tick(&msg->timer, GameTime_GetSpeed());
    return false;
}
