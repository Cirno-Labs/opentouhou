#include "th08/gui/state.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/bullet_pool.h"
#include "th08/buttons.h"
#include "th08/enemy.h"
#include "th08/game_time.h"
#include "th08/gui/draw.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/progress.h"
#include "th08/screen_effect.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"
#include "th08/spell_card.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/note.h"

#include <string.h>

#define M_CALC_PRIORITY 15
#define M_ASCII_SCRIPT_CLOCK_STEP 3
#define M_ASCII_SCRIPT_DIFFICULTY 0x19
#define M_ASCII_SCRIPT_OVERLAY 0x1a
#define M_ASCII_CLOCK_STEP_SPRITE 0x80
#define M_ASCII_DIFFICULTY_SPRITE 0x11b
#define M_ASCII_LAST_WORD_SPRITE 0x120
#define M_FRONT_SLOT 10
#define M_FRONT_SPRITE 0x600
#define M_FRONT_ART_TARGET 10
#define M_LOADING_SLOT 0xc
// The HUD redraws whole for 60 frames as a stage's load ends, and for at
// least 8 while the skip button is held.
#define M_LOAD_REDRAW_FRAMES 60
#define M_SKIP_REDRAW_FRAMES 8
#define M_LOADING_SCRIPT 0x640
#define M_TEXT_SLOT 0xd
#define M_TEXT_SCRIPT 0x800
#define M_TIMES_SLOT 0xe
#define M_LINE_SCRIPT 0x700 // the first of text.anm
#define M_LAST_WORD_CARD 0xcd // spell card practice from here on: Last Words
#define M_FONT_SIZE 15
#define M_BONUS_POPUP_FRAMES 250
#define M_NOTICE_POPUP_FRAMES 180
#define M_SPELL_BONUS_POPUP_FRAMES 280
#define M_SPELL_FAILED GUI_NOTICE_SPELL_BONUS_FAILED
// Tells how a frame of the dialogue script ended.
typedef enum {
    M_RUN_ENDED,
    M_RUN_WAITING, // the next instruction is not due yet
    M_RUN_HALTED, // an instruction holds the script and its timer
} M_RUN;

// Tells how a frame of a dialogue wait ended.
typedef enum {
    M_WAIT_HELD,
    M_WAIT_RAN_OUT,
    M_WAIT_PRESSED, // the shoot button ended it
} M_WAIT;

static GUI m_Gui;
const GUI *const g_Gui = &m_Gui;

static const int32_t m_ClearBonuses[STAGE_COUNT] = {
    1000000, 1500000, 2000000, 2500000, 2500000,
    3000000, 4000000, 6000000, 6660000,
};

static const uint32_t m_TextColors[MSG_PORTRAIT_COUNT] = {
    COLOR_ARGB(0x00, 0xe8, 0xf0, 0xff),
    COLOR_ARGB(0x00, 0xf0, 0xe8, 0xff),
    COLOR_ARGB(0x00, 0xff, 0xe8, 0xf0),
    COLOR_ARGB(0x00, 0xff, 0xe8, 0xf0),
};

static const char *const m_LoadingPaths[SHOT_TYPE_COUNT] = {
    "loading00.anm",  "loading01.anm",  "loading02.anm",  "loading03.anm",
    "loading00h.anm", "loading00a.anm", "loading01h.anm", "loading01a.anm",
    "loading02h.anm", "loading02a.anm", "loading03h.anm", "loading03a.anm",
};

static const char *const m_TextPaths[STAGE_COUNT] = {
    "stg1txt.anm", "stg2txt.anm", "stg3txt.anm", "stg4atxt.anm", "stg4btxt.anm",
    "stg5txt.anm", "stg6txt.anm", "stg7txt.anm", "stg8txt.anm",
};

// Names the dialogue file of each stage and team; a character alone takes
// their team's.
static const char *const m_MsgPaths[STAGE_COUNT][4] = {
    { "msg1a.dat", "msg1b.dat", "msg1c.dat", "msg1d.dat" },
    { "msg2a.dat", "msg2b.dat", "msg2c.dat", "msg2d.dat" },
    { "msg3a.dat", "msg3b.dat", "msg3c.dat", "msg3d.dat" },
    { "msg4dm.dat", "msg4ab.dat", "msg4ac.dat", "msg4dm.dat" },
    { "msg4ba.dat", "msg4dm.dat", "msg4dm.dat", "msg4bd.dat" },
    { "msg5a.dat", "msg5b.dat", "msg5c.dat", "msg5d.dat" },
    { "msg6a.dat", "msg6b.dat", "msg6c.dat", "msg6d.dat" },
    { "msg7a.dat", "msg7b.dat", "msg7c.dat", "msg7d.dat" },
    { "msg8a.dat", "msg8b.dat", "msg8c.dat", "msg8d.dat" },
};

static const GUI_PRACTICE_SONG m_PracticeSongs[] = {
    { 1, 1, "th08_00.mid", 0, false },    { 12, 2, "th08_03.mid", 1, false },
    { 16, 3, "th08_04.mid", 0, false },   { 31, 4, "th08_05.mid", 1, false },
    { 35, 5, "th08_06.mid", 0, false },   { 53, 6, "th08_07.mid", 1, false },
    { 76, 8, "th08_09.mid", 1, false },   { 99, 9, "th08_10.mid", 1, false },
    { 118, 11, "th08_12.mid", 1, false }, { 122, 12, "th08_13.mid", 0, false },
    { 142, 13, "th08_14.mid", 1, false }, { 146, 15, "th08_13b.mid", 2, true },
    { 150, 12, "th08_13.mid", 0, false }, { 170, 14, "th08_15.mid", 1, false },
    { 190, 15, "th08_13b.mid", 2, true }, { 193, 16, "th08_18.mid", 0, false },
    { 204, 17, "th08_19.mid", 1, false }, { 222, 20, "th08_20.mid", 2, false },
};

static const MSG_LIMITS m_MsgLimits = {
    .last_op = MSG_OP_START_CHOICE,
    .song_count = STAGE_SONG_COUNT,
    .song_stops = true,
    .side_count = MSG_PORTRAIT_COUNT,
    .interrupt_count = MSG_PORTRAIT_COUNT,
    .text_key = 0x77,
};

static MSG_FILE m_Msg;
static CHAIN_ELEM m_CalcElem;

// Returns whether the interface stays loaded: into the next stage, and
// through a retry in a practice or in Extra, which breaks the last play
// area up into tiles. A retry of the main game loads it anew.
static bool M_KeepsInterface(void)
{
    const bool stays = g_Session->run.in_practice
        || g_Session->run.difficulty >= DIFFICULTY_EXTRA;
    return g_Session->run.stage_cleared || (g_Session->run.retried && stays);
}

static bool M_IsFinalStage(void)
{
    return g_Session->run.stage >= STAGE_6A;
}

static GFX_RECT M_SpriteRect(const int32_t sprite)
{
    const ANM_SPRITE *const data = Anm_GetSpriteEntry(sprite);
    const int32_t left = (int32_t)data->x0;
    const int32_t top = (int32_t)data->y0;
    return (GFX_RECT) {
        left,
        top,
        (int32_t)data->x1 - left,
        (int32_t)data->y1 - top,
    };
}

// Copies the art of sprite of front.anm's second texture to where sprite
// 10 shows it.
static void M_ShowArt(const int32_t sprite)
{
    Result_Log(
        Anm_CopyTextureRect(
            ANM_SLOT_TEXTURE(M_FRONT_SLOT, 0),
            M_SpriteRect(M_FRONT_SPRITE + M_FRONT_ART_TARGET),
            ANM_SLOT_TEXTURE(M_FRONT_SLOT, 1),
            M_SpriteRect(M_FRONT_SPRITE + sprite)),
        LOG_LEVEL_WARNING);
}

// Requests the copy of the play area into the loading bar's sprite.
static void M_CaptureBar(void)
{
    if (!Gfx_IsStarted()) {
        return;
    }
    const ANM_SPRITE *const sprite = m_Gui.loading.bar.sprite_data;
    ASSERT(sprite != nullptr);
    Anm_RequestScreenCopy(
        ANM_SLOT_TEXTURE(ASCII_CAPTURE_SLOT, 0),
        (GFX_RECT) { 32, 16, 384, 448 },
        (GFX_RECT) {
            (int32_t)sprite->x0,
            (int32_t)sprite->y0,
            (int32_t)sprite->width,
            (int32_t)sprite->height,
        });
}

static bool M_SkipHeld(void)
{
    return m_Gui.msg.skippable && Buttons_DecodeWord(g_Buttons->play_word).skip;
}

static bool M_Pressed(const uint16_t mask)
{
    return (g_Buttons->play_word & mask) != 0
        && (g_Buttons->previous_play_word & mask) == 0;
}

static void M_UpdatePopup(
    GUI_POPUP *const popup, const int32_t frames, const bool slide)
{
    if (!popup->shown) {
        return;
    }
    if (slide) {
        popup->pos.x = popup->timer.current < 30
            ? Timer_GetFloat(&popup->timer) * -312.0f / 30.0f + 416.0f
            : 104.0f;
    }
    if (popup->timer.current >= frames) {
        popup->shown = false;
    }
    Timer_TickAt(&popup->timer, GameTime_GetSpeed());
}

static uint8_t M_Alpha(const ANM_VM *const vm)
{
    return (uint8_t)(vm->color >> 24);
}

// Fades the clock to 0x40 while the player is near it, and back.
static void M_FadeClock(void)
{
    const uint8_t alpha = M_Alpha(&m_Gui.clock);
    if (alpha == 0) {
        return;
    }
    if (g_Player->pos.x >= 64.0f && g_Player->pos.y < 128.0f) {
        if (alpha > 0x40) {
            Anm_SetAlpha(&m_Gui.clock, alpha - 4);
        }
    } else if (alpha < 0xff) {
        Anm_SetAlpha(&m_Gui.clock, alpha <= 0xfb ? alpha + 4 : 0xff);
    }
}

static int32_t M_StageClearTotal(void)
{
    int32_t total = m_Gui.stage_clear.bonus + m_Gui.stage_clear.graze * 50
        + m_Gui.stage_clear.point_items * 5000
        + m_Gui.stage_clear.time_orbs * 100;
    if (M_IsFinalStage() && !g_Session->run.in_practice) {
        total += (int32_t)g_Session->player.lives * 2500000;
        total += (int32_t)g_Session->player.bombs * 500000;
    }
    if (g_Session->run.stage == STAGE_6B) {
        total += (12 - g_Session->night.clock) * 2000000;
    }
    switch (g_Session->run.difficulty) {
    case DIFFICULTY_EASY:
        total /= 2;
        break;
    case DIFFICULTY_HARD:
        total = total * 12 / 10;
        break;
    case DIFFICULTY_LUNATIC:
        total = total * 15 / 10;
        break;
    case DIFFICULTY_EXTRA:
        total *= 2;
        break;
    default:
        break;
    }
    switch (g_Settings->lives) {
    case 3:
        return total * 5 / 10;
    case 4:
        return total * 2 / 10;
    case 5:
        return total / 10;
    case 6:
        return total / 20;
    default:
        return total;
    }
}

// Counts the night's time on the stage clear screen up to its end; the
// shoot or skip button counts four times as fast.
static void M_CountTime(GUI_RESULT *const result)
{
    if (g_Session->run.stage < STAGE_6A && m_Gui.stage_clear.counted != 0
        && m_Gui.stage_clear.counted >= m_Gui.stage_clear.end_time) {
        result->stage_ended = true;
    }
    if (m_Gui.stage_clear.counted == 0
        || m_Gui.stage_clear.counted == m_Gui.stage_clear.end_time) {
        return;
    }
    if (m_Gui.stage_clear.count_frames < 60
        || m_Gui.stage_clear.counted >= m_Gui.stage_clear.end_time) {
        m_Gui.stage_clear.count_frames++;
        return;
    }
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    m_Gui.stage_clear.counted += held.shoot || held.skip ? 4 : 1;
    if (m_Gui.stage_clear.counted > m_Gui.stage_clear.end_time) {
        m_Gui.stage_clear.counted = m_Gui.stage_clear.end_time;
    }
}

static void M_UpdateInterface(GUI_RESULT *const result)
{
    GUI *const gui = &m_Gui;
    Gui_StepHud();
    Anm_StepVms(gui->titles.tracks, GUI_TRACK_TITLE_COUNT);
    if (!g_Session->run.in_spell_card_practice
        && M_Alpha(&gui->titles.tracks[0]) != 0) {
        Anm_Step(&gui->titles.time);
    }
    Anm_Step(&gui->clock_step);
    Anm_Step(&gui->clock);
    M_FadeClock();
    Anm_Step(&gui->lives_bombs_overlay);
    Anm_Step(&gui->difficulty);
    if (gui->loading.icon.sprite >= 0) {
        if (Anm_Step(&gui->loading.icon)) {
            gui->loading.icon.sprite = -1;
        }
        if (Anm_Step(&gui->loading.bar)) {
            gui->loading.bar.sprite = -1;
        }
        Anm_StepVms(gui->loading.trail, GUI_LOADING_TRAIL_COUNT);
    }
    Gui_StepTiles();
    M_UpdatePopup(&gui->popups.bonus, M_BONUS_POPUP_FRAMES, true);
    M_UpdatePopup(&gui->popups.notice, M_NOTICE_POPUP_FRAMES, true);
    M_UpdatePopup(&gui->popups.spell_bonus, M_SPELL_BONUS_POPUP_FRAMES, false);
    if (gui->stage_clear.shown == 1) {
        gui->stage_clear.total = M_StageClearTotal();
        for (int32_t i = 0; i < 10; i++) {
            Session_AddScore(gui->stage_clear.total);
        }
        gui->stage_clear.shown++;
    }
    M_CountTime(result);
}

// Makes portrait who speak: the one in front steps back, to the other
// side's place when the speaker changes sides.
static void M_SetSpeaker(const int32_t who)
{
    GUI *const gui = &m_Gui;
    if (gui->msg.active_portrait != who) {
        for (int32_t i = 0; i < MSG_PORTRAIT_COUNT; i++) {
            const bool other_side = gui->msg.active_portrait == i
                && gui->msg.active_portrait / 2 != who / 2;
            gui->msg.portraits[i].pending_interrupt = other_side ? 6 : 4;
        }
    }
    gui->msg.portraits[who].pending_interrupt = 3;
    gui->msg.active_portrait = who;
    gui->msg.speaker = who;
    gui->msg.new_page = true;
}

static void M_SetFace(const int32_t who, const int32_t sprite)
{
    Anm_SetSprite(
        &m_Gui.msg.portraits[who], SpellCard_FaceSprite(who) + sprite);
}

// Starts the portrait script or sprite of instr. Retail reads the width of
// the new sprite at once, so a script or sprite without one crashes it.
static void M_ShowPortrait(const MSG_INSTR *const instr)
{
    ANM_VM *const portrait = &m_Gui.msg.portraits[instr->who];
    const int32_t first = SpellCard_FaceSprite(instr->who);
    if (instr->opcode == MSG_OP_PORTRAIT_SCRIPT) {
        Anm_StartScript(portrait, first + instr->index);
        ASSERT(portrait->sprite_data != nullptr);
        portrait->pos_offset.x =
            portrait->sprite_data->width > 128.0f ? -112.0f : 0.0f;
        return;
    }
    Anm_SetSprite(portrait, first + instr->index);
    ASSERT(portrait->sprite_data != nullptr);
    if (portrait->sprite_data->width > 256.0f) {
        portrait->pos_offset.x = -208.0f;
        portrait->pos_offset.y = -50.0f;
    } else if (portrait->sprite_data->width > 128.0f) {
        portrait->pos_offset.x = -80.0f;
    } else {
        portrait->pos_offset.x = 0.0f;
    }
}

static void M_WriteLine(
    const int32_t line, const int32_t color_of, const MSG_INSTR *const instr)
{
    ANM_VM *const vm = &m_Gui.msg.lines[line];
    if (instr->removes_note) {
        Note_Remove();
    }
    Anm_StartScript(vm, M_LINE_SCRIPT + line);
    vm->font_height = M_FONT_SIZE;
    vm->font_width = M_FONT_SIZE;
    Result_Log(
        Anm_RenderText(vm, m_TextColors[color_of], 0, "%s", instr->text),
        LOG_LEVEL_WARNING);
    m_Gui.msg.wait_frames = 0;
}

static void M_BlankLine(const int32_t color_of)
{
    if (m_Gui.msg.lines[1].script_index >= 0) {
        Result_Log(
            Anm_RenderText(
                &m_Gui.msg.lines[1], m_TextColors[color_of], 0, "%s", " "),
            LOG_LEVEL_WARNING);
    }
}

static void M_WriteText(const MSG_INSTR *const instr)
{
    if (m_Gui.msg.new_page) {
        M_BlankLine(m_Gui.msg.speaker);
        m_Gui.msg.next_line = 0;
    }
    M_WriteLine(m_Gui.msg.next_line, m_Gui.msg.speaker, instr);
    m_Gui.msg.new_page = false;
    m_Gui.msg.next_line++;
}

// Runs a frame of a wait of frames. The shoot button ends it once
// min_frames have passed, on the frame it is pressed.
static M_WAIT M_Waits(const int32_t frames, const int32_t min_frames)
{
    if (M_Pressed(BUTTONS_MASK_shoot) && m_Gui.msg.wait_frames >= min_frames) {
        return M_WAIT_PRESSED;
    }
    if (m_Gui.msg.wait_frames >= frames) {
        m_Gui.msg.new_page = true;
        m_Gui.msg.min_wait_frames = 30;
        return M_WAIT_RAN_OUT;
    }
    m_Gui.msg.wait_frames++;
    return M_WAIT_HELD;
}

// Lets the up and down buttons pick a choice line, and returns whether
// the choice holds the script this frame.
static bool M_Chooses(const int32_t frames)
{
    GUI *const gui = &m_Gui;
    if (M_Pressed(BUTTONS_MASK_up)) {
        if (gui->msg.clear_level == 1) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
        }
        gui->msg.clear_level = 0;
    }
    if (M_Pressed(BUTTONS_MASK_down)) {
        if (gui->msg.clear_level == 0) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
        }
        gui->msg.clear_level = 1;
    }
    gui->msg.lines[gui->msg.clear_level].color = COLOR_WHITE;
    gui->msg.lines[1 - gui->msg.clear_level].color =
        COLOR_ARGB(0xe0, 0x60, 0x60, 0x60);
    const M_WAIT wait = M_Waits(frames, 60);
    if (wait == M_WAIT_PRESSED) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    return wait == M_WAIT_HELD;
}

static void M_PlaySong(const int32_t song)
{
    if (song < 0) {
        Sound_StopMusic();
        return;
    }
    ANM_VM *const title = &m_Gui.titles.tracks[3];
    Anm_StartScript(title, M_TEXT_SCRIPT + 3);
    Anm_SetSprite(title, M_TEXT_SCRIPT + 3 + song);
    Sound_PlayMusic(g_Stage->data.song_paths[song]);
}

static void M_StartLoadingTrail(void)
{
    Anm_StartScript(&m_Gui.loading.icon, M_LOADING_SCRIPT);
    Anm_StartScript(&m_Gui.loading.bar, ASCII_CAPTURE_SPRITE + 1);
    M_CaptureBar();
    for (int32_t i = 0; i < GUI_LOADING_TRAIL_COUNT; i++) {
        ANM_VM *const trail = &m_Gui.loading.trail[i];
        Anm_StartScript(trail, ASCII_CAPTURE_SPRITE + 2);
        trail->int_vars[4] = i * 4 + 3;
        Anm_SetAlpha(trail, (uint8_t)(0x40 - i * 2));
    }
}

static void M_ClearStage(void)
{
    GUI *const gui = &m_Gui;
    const int32_t stage = g_Session->run.stage;
    gui->stage_clear.power = g_Session->player.power;
    gui->stage_clear.point_items = g_Session->player.point_items;
    gui->stage_clear.time_orbs = g_Session->night.time_orbs;
    gui->stage_clear.graze = g_Session->player.graze;
    gui->stage_clear.start_time = g_Session->night.clock * 30 + 660;
    gui->stage_clear.clock_step = Session_GetClockStep();
    Session_AddClock((int8_t)gui->stage_clear.clock_step);
    gui->stage_clear.bonus = m_ClearBonuses[stage];
    gui->stage_clear.end_time = g_Session->night.clock * 30 + 660;
    gui->stage_clear.counted = gui->stage_clear.start_time;
    gui->stage_clear.count_frames = 0;
    gui->stage_clear.shown = 1;
    if (!M_IsFinalStage()) {
        Anm_StartScript(&gui->clock_step, M_ASCII_SCRIPT_CLOCK_STEP);
        Anm_SetSprite(
            &gui->clock_step,
            gui->stage_clear.clock_step + M_ASCII_CLOCK_STEP_SPRITE);
        M_StartLoadingTrail();
    } else {
        gui->clock_step.script = nullptr;
    }
    gui->clock_step.pending_interrupt = 1;
    const uint8_t shot = g_Session->run.character;
    const bool ghost = shot == SHOT_TYPE_GHOST_TEAM || shot == SHOT_TYPE_YOUMU
        || shot == SHOT_TYPE_YUYUKO;
    if (!M_IsFinalStage() && g_Session->player.bombs < 3.0f && ghost) {
        Session_AddBombs(1);
        Sound_PlayEffect(SOUND_EFFECT_CARD_GET);
        Gui_RedrawBombs(2);
    }
}

static M_RUN M_RunInstrs(GUI_RESULT *const result)
{
    GUI *const gui = &m_Gui;
    while (true) {
        const MSG_SCRIPT *const script = &m_Msg.scripts[gui->msg.script];
        const MSG_INSTR *const instr = &script->instrs[gui->msg.pc];
        if (gui->msg.timer.current < instr->time) {
            return M_RUN_WAITING;
        }
        switch (instr->opcode) {
        case MSG_OP_END:
            gui->msg.script = GUI_MSG_NONE;
            return M_RUN_ENDED;
        case MSG_OP_SPEAKER:
            M_SetSpeaker(instr->who);
            for (int32_t i = 0; i < MSG_PORTRAIT_COUNT; i++) {
                if (instr->sprites[i] >= 0) {
                    M_SetFace(i, instr->sprites[i]);
                }
            }
            break;
        case MSG_OP_SPEAKER_SPRITE:
            M_SetSpeaker(instr->who);
            if (instr->sprites[0] >= 0) {
                M_SetFace(instr->who, instr->sprites[0]);
            }
            break;
        case MSG_OP_PORTRAIT_SCRIPT:
        case MSG_OP_PORTRAIT_SPRITE:
            M_ShowPortrait(instr);
            break;
        case MSG_OP_LINE:
            if (instr->index == 0) {
                M_BlankLine(instr->who);
            }
            M_WriteLine(instr->index, instr->who, instr);
            break;
        case MSG_OP_TEXT:
            M_WriteText(instr);
            break;
        case MSG_OP_FIRST_CHOICE:
            M_WriteLine(0, 0, instr);
            break;
        case MSG_OP_SECOND_CHOICE:
            M_WriteLine(1, 0, instr);
            break;
        case MSG_OP_CHOOSE:
            if (M_Chooses(instr->value)) {
                return M_RUN_HALTED;
            }
            break;
        case MSG_OP_START_CHOICE:
            Session_SetClearLevel(gui->msg.clear_level);
            Gui_StartMsg(gui->msg.clear_level + 1);
            continue;
        case MSG_OP_WAIT:
            if (!M_SkipHeld()) {
                const M_WAIT wait =
                    M_Waits(instr->value, gui->msg.min_wait_frames);
                if (wait == M_WAIT_HELD) {
                    return M_RUN_HALTED;
                }
                if (wait == M_WAIT_PRESSED) {
                    gui->msg.new_page = true;
                    gui->msg.min_wait_frames = 8;
                }
            }
            break;
        case MSG_OP_INTERRUPT:
            gui->msg.portraits[instr->who].pending_interrupt = instr->index;
            break;
        case MSG_OP_RELEASE_TIMELINE:
            gui->msg.timeline_release++;
            break;
        case MSG_OP_SONG:
            M_PlaySong(instr->value);
            break;
        case MSG_OP_NAMEPLATE:
            Anm_StartScript(
                &gui->msg.nameplates[0], SpellCard_FaceSprite(2) + 1);
            gui->msg.wait_frames = 0;
            break;
        case MSG_OP_STAGE_CLEAR:
            M_ClearStage();
            result->stage_cleared = true;
            break;
        case MSG_OP_HALT:
            return M_RUN_HALTED;
        case MSG_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(4.0f);
            break;
        case MSG_OP_FADE_OUT_SCREEN:
            ScreenEffect_FadeOutScreen(
                0x1ba, COLOR_ARGB(0x00, 0xff, 0xff, 0xff));
            Gui_RedrawHud(0x1ba);
            break;
        case MSG_OP_NEXT_SCENE:
            if (M_IsFinalStage()) {
                result->stage_ended = true;
            }
            return M_RUN_HALTED;
        case MSG_OP_SKIPPABLE:
            gui->msg.skippable = instr->value != 0;
            break;
        case MSG_OP_TEXT_BOX:
            gui->msg.text_box_shown = instr->value != 0;
            break;
        default:
            break;
        }
        gui->msg.pc++;
    }
}

static void M_RunMsg(GUI_RESULT *const result)
{
    GUI *const gui = &m_Gui;
    if (gui->msg.script < 0) {
        return;
    }
    if (gui->msg.timeline_release > 0) {
        gui->msg.timeline_release--;
    }
    if (M_SkipHeld()) {
        Timer_Set(
            &gui->msg.timer,
            m_Msg.scripts[gui->msg.script].instrs[gui->msg.pc].time);
    }
    if (g_Player->state.value != PLAYER_DYING) {
        ItemPool_CollectAll();
    }
    switch (M_RunInstrs(result)) {
    case M_RUN_ENDED:
        return;
    case M_RUN_WAITING:
        Timer_TickAt(&gui->msg.timer, GameTime_GetSpeed());
        break;
    case M_RUN_HALTED:
        break;
    }
    Anm_StepVms(gui->msg.portraits, MSG_PORTRAIT_COUNT);
    Anm_StepVms(gui->msg.lines, MSG_LINE_COUNT);
    Anm_StepVms(gui->msg.nameplates, MSG_LINE_COUNT);
    if (gui->msg.timer.current < GUI_BOX_OPEN_FRAMES && M_SkipHeld()) {
        Timer_Set(&gui->msg.timer, GUI_BOX_OPEN_FRAMES);
    }
}

GUI_RESULT Gui_Update(void)
{
    GUI_RESULT result = {};
    M_UpdateInterface(&result);
    M_RunMsg(&result);
    const bool skips = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
    if (skips && g_GuiDraw->redraw_frames < M_SKIP_REDRAW_FRAMES) {
        Gui_RedrawHud(M_SKIP_REDRAW_FRAMES);
    }
    m_Gui.frames++;
    return result;
}

static void M_HideInterface(void)
{
    m_Gui.loading.icon.sprite = -1;
    m_Gui.loading.caption.sprite = -1;
    m_Gui.loading.bar.sprite = -1;
    Gui_StopTiles();
}

static RESULT M_LoadMsg(void)
{
    const uint8_t shot = g_Session->run.character;
    const int32_t team =
        shot < SHOT_TYPE_REIMU ? shot : (shot - SHOT_TYPE_REIMU) / 2;
    const char *const path = m_MsgPaths[g_Session->run.stage][team];
    Msg_Free(&m_Msg);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = Msg_Load(&reader, &m_MsgLimits, &m_Msg);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    m_Gui.msg.script = GUI_MSG_NONE;
    m_Gui.msg.pc = 0;
    return OK;
}

static RESULT M_LoadInterface(void)
{
    memset(&m_Gui, 0, sizeof(m_Gui));
    Gui_ResetDraw();
    MUST(Anm_Load(M_FRONT_SLOT, "front.anm", M_FRONT_SPRITE));
    M_HideInterface();
    MUST(Anm_Load(M_TIMES_SLOT, "times.anm", GUI_TIMES_SCRIPT));
    MUST(Anm_Load(
        M_LOADING_SLOT, m_LoadingPaths[g_Session->run.character],
        M_LOADING_SCRIPT));
    Anm_StartScript(&m_Gui.lives_bombs_overlay, M_ASCII_SCRIPT_OVERLAY);
    Anm_StartScript(&m_Gui.difficulty, M_ASCII_SCRIPT_DIFFICULTY);
    const int32_t difficulty =
        M_ASCII_DIFFICULTY_SPRITE + g_Session->run.difficulty;
    const bool last_word = g_Session->run.in_spell_card_practice
        && g_Session->run.practice_spell_card >= M_LAST_WORD_CARD;
    Anm_SetSprite(
        &m_Gui.difficulty, last_word ? M_ASCII_LAST_WORD_SPRITE : difficulty);
    return OK;
}

static RESULT M_Load(void)
{
    const int32_t stage = g_Session->run.stage;
    FAIL_IF(stage < STAGE_1 || stage > STAGE_EXTRA, "no stage %d", stage);
    if (!M_KeepsInterface()) {
        MUST(M_LoadInterface());
    } else {
        M_HideInterface();
        Anm_StartScript(&m_Gui.loading.bar, ASCII_CAPTURE_SPRITE + 1);
        m_Gui.loading.bar.pending_interrupt = 1;
        Gui_StartTiles();
    }
    Gui_HideClock();
    Anm_StartScriptAtOrigin(&m_Gui.titles.time, GUI_TIMES_SCRIPT);
    Anm_SetSprite(
        &m_Gui.titles.time, GUI_TIMES_SCRIPT + g_Session->night.clock);
    if (!g_Session->run.in_spell_card_practice) {
        MUST(M_LoadMsg());
    }
    const bool last_word = g_Session->run.in_spell_card_practice
        && g_Session->run.practice_spell_card >= M_LAST_WORD_CARD;
    MUST(Anm_Load(
        M_TEXT_SLOT, m_TextPaths[last_word ? STAGE_EXTRA : stage],
        M_TEXT_SCRIPT));
    if (!M_KeepsInterface()) {
        Gui_StartHud();
    }
    m_Gui.frames = 0;
    m_Gui.boss.present = false;
    Gui_HideBossBar();
    m_Gui.boss.health = 0.0f;
    const GUI_PRACTICE_SONG *const song = Gui_GetPracticeSong();
    if (!g_Session->run.in_spell_card_practice) {
        Anm_StartVmSeries(
            m_Gui.titles.tracks, M_TEXT_SCRIPT, GUI_TRACK_TITLE_COUNT);
    } else if (song != nullptr && (!g_Session->run.retried || song->restarts)) {
        Anm_StartVmSeries(m_Gui.titles.tracks, M_TEXT_SCRIPT + 3, 1);
        Anm_SetSprite(&m_Gui.titles.tracks[0], M_TEXT_SCRIPT + 3 + song->title);
    }
    m_Gui.msg.script = GUI_MSG_NONE;
    m_Gui.stage_clear.shown = 0;
    m_Gui.popups.bonus.shown = false;
    m_Gui.popups.notice.shown = false;
    m_Gui.popups.spell_bonus.shown = false;
    Gui_RedrawLives(2);
    Gui_RedrawBombs(2);
    Gui_RedrawGraze(2);
    Gui_RedrawPoints(2);
    Gui_RedrawPower(2);
    Gui_RedrawTimeOrbs(2);
    Anm_StartScript(&m_Gui.clock_step, M_ASCII_SCRIPT_CLOCK_STEP);
    m_Gui.stage_clear.counted = 0;
    Gui_RedrawHud(M_LOAD_REDRAW_FRAMES);
    return OK;
}

static void M_Release(void)
{
    Anm_Free(M_TEXT_SLOT);
    Msg_Free(&m_Msg);
    m_Gui.msg.script = GUI_MSG_NONE;
    if (!M_KeepsInterface()) {
        Anm_Free(M_FRONT_SLOT);
        Anm_Free(M_LOADING_SLOT);
        Anm_Free(M_TIMES_SLOT);
    }
}

static RESULT M_Added(void *const arg)
{
    const RESULT result = M_Load();
    if (!IS_OK(result)) {
        M_Release();
    }
    return result;
}

static void M_Deleted(void *const arg)
{
    M_Release();
}

static void M_ShowPopup(
    GUI_POPUP *const popup, const VEC3 pos, const int32_t value)
{
    popup->pos = pos;
    popup->shown = true;
    Timer_Set(&popup->timer, 0);
    popup->value = value;
    Gui_RedrawHud(2);
}

static void M_ShowNotice(const GUI_NOTICE kind)
{
    M_ShowPopup(&m_Gui.popups.notice, (VEC3) { 416.0f, 168.0f, 0.0f }, 0);
    m_Gui.popups.notice_kind = kind;
}

RESULT Gui_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    Chain_InitElem(&m_CalcElem, calc, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

// Picks the ending dialogue after stage 5, script 1 to 3, and keeps
// whether it leads to 6B as the clear level. Without continues, the clears
// of the shot type pick it, or in a replay those it was recorded with.
static int32_t M_PickEnding(void)
{
    const int32_t shot = g_Session->run.character;
    int32_t level = 0;
    if (g_Session->stats.continues_used > 0) {
        level = 0;
    } else if (g_Session->run.in_replay) {
        const uint8_t recorded = g_Session->run.replay_clear_level;
        level = recorded <= 2 ? recorded : 0;
    } else if (Progress_HasExtraOpen(shot)) {
        level = 2;
    } else if (Progress_HasClearedFinalA(shot)) {
        level = 1;
    }
    m_Gui.msg.clear_level = level != 0 ? 1 : 0;
    Session_SetClearLevel(m_Gui.msg.clear_level);
    return level + 1;
}

// Picks the script that replaces index: the ending dialogue after stage
// 5, and the short one late in the night on stage 6B.
static int32_t M_PickScript(const int32_t index)
{
    const int32_t stage = g_Session->run.stage;
    if (index == 10) {
        return stage == STAGE_5 ? M_PickEnding() : index;
    }
    if (index >= 6 && stage == STAGE_6B && g_Session->night.clock >= 12) {
        return 5;
    }
    return index;
}

void Gui_StartMsg(const int32_t index)
{
    ASSERT(index >= 0);
    GUI *const gui = &m_Gui;
    memset(&gui->msg, 0, sizeof(gui->msg));
    if (index == 0) {
        switch (g_Session->run.stage) {
        case STAGE_5:
            M_ShowArt(0x16);
            break;
        case STAGE_6A:
            Stage_UseSpellBackgrounds(2, g_Stage->spell_background.count);
            break;
        case STAGE_6B:
            SpellCard_SwapBossFaces();
            Stage_UseSpellBackgrounds(2, g_Stage->spell_background.count);
            M_ShowArt(0x18);
            break;
        case STAGE_EXTRA:
            SpellCard_SwapBossFaces();
            Stage_UseSpellBackgrounds(2, g_Stage->spell_background.count);
            M_ShowArt(0x19);
            break;
        default:
            break;
        }
    }
    const int32_t picked = M_PickScript(index);
    ASSERT(picked < m_Msg.count);
    gui->msg.script = picked;
    gui->msg.pc = 0;
    gui->msg.lines[0].script_index = -1;
    gui->msg.lines[1].script_index = -1;
    gui->msg.text_box_shown = true;
    gui->msg.skippable = true;
    gui->msg.min_wait_frames = 6;
    gui->msg.new_page = true;
    gui->msg.active_portrait = -1;
    BulletPool_ClearAllToItems();
    EnemyPool_ClearForBonus(0, 0);
    ItemPool_CollectAll();
}

bool Gui_IsMsgRunning(void)
{
    return m_Gui.msg.script >= 0;
}

bool Gui_MsgHoldsTimeline(void)
{
    return m_Gui.msg.timeline_release == 0 && m_Gui.msg.script >= 0;
}

bool Gui_IsMsgSkippable(void)
{
    return m_Gui.msg.skippable;
}

bool Gui_IsLoadingShown(void)
{
    return m_Gui.loading.icon.sprite >= 0 && m_Gui.loading.icon.stopped;
}

void Gui_StartLoadingBar(void)
{
    Anm_StartScript(&m_Gui.loading.bar, ASCII_CAPTURE_SPRITE + 1);
    M_CaptureBar();
}

void Gui_ShowSpellCardBonus(const int32_t bonus)
{
    M_ShowPopup(
        &m_Gui.popups.spell_bonus, (VEC3) { 224.0f, 16.0f, 0.0f }, bonus);
}

void Gui_ShowBonusPopup(const int32_t bonus)
{
    M_ShowPopup(&m_Gui.popups.bonus, (VEC3) { 416.0f, 48.0f, 0.0f }, bonus);
}

void Gui_ShowFullPowerPopup(void)
{
    M_ShowNotice(GUI_NOTICE_FULL_POWER);
}

void Gui_ShowSpellFailedPopup(const bool last_spell)
{
    M_ShowNotice(last_spell ? GUI_NOTICE_LAST_SPELL_FAILED : M_SPELL_FAILED);
}

void Gui_StartClock(void)
{
    Anm_StartScriptAtOrigin(&m_Gui.clock, GUI_TIMES_SCRIPT + 2);
    Anm_SetSprite(&m_Gui.clock, GUI_TIMES_SCRIPT + g_Session->night.clock);
}

void Gui_AdvanceClock(void)
{
    Anm_SetSprite(&m_Gui.clock, GUI_TIMES_SCRIPT + g_Session->night.clock);
    m_Gui.clock.pending_interrupt = 1;
}

void Gui_AdvanceClockToEnd(void)
{
    Anm_SetSprite(&m_Gui.clock, GUI_TIMES_SCRIPT + g_Session->night.clock);
    m_Gui.clock.pending_interrupt = 2;
}

void Gui_HideClock(void)
{
    Anm_SetAlpha(&m_Gui.clock, 0);
}

void Gui_ShowBoss(void)
{
    m_Gui.boss.present = true;
    m_Gui.boss.health = 1.0f;
}

void Gui_HideBoss(void)
{
    m_Gui.boss.present = false;
}

void Gui_ShowBossSeconds(const int32_t seconds)
{
    m_Gui.boss.seconds = seconds;
}

void Gui_ShowBossHealth(const float health)
{
    m_Gui.boss.health = health;
}

void Gui_ShowBossLives(const int32_t lives)
{
    m_Gui.boss.lives = lives;
}

void Gui_ClearBossSections(void)
{
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        m_Gui.boss.sections[i].end = 0.0f;
        m_Gui.boss.sections[i].start = 0.0f;
    }
}

void Gui_ShowBossSection(
    const int32_t index, const float end, const float start,
    const int32_t color)
{
    m_Gui.boss.sections[index].end = end;
    m_Gui.boss.sections[index].start = start;
    m_Gui.boss.sections[index].color = color;
}

// Returns the sprite of front.anm's second texture that holds the name of
// the stage's boss, or -1 for a practised card that keeps the name there.
static int32_t M_PickBossName(void)
{
    const bool practice = g_Session->run.in_spell_card_practice;
    const int32_t card = g_Session->run.practice_spell_card;
    switch (g_Session->run.stage) {
    case STAGE_2:
        return 0x11;
    case STAGE_3:
        return 0x12;
    case STAGE_4A:
        if (!practice || card == 0xd6) {
            return 0x13;
        }
        if (card >= 0xd8 && card <= 0xdd) {
            return 0x1a + card - 0xd8;
        }
        return -1;
    case STAGE_4B:
        return 0x14;
    case STAGE_5:
        return !practice || card == 0xd4 ? 0x15 : 0x16;
    case STAGE_6A:
        return 0x17;
    case STAGE_6B:
        return !practice || (card >= 0x93 && card <= 0x96) ? 0x17 : 0x18;
    case STAGE_EXTRA: {
        const bool first = (card >= 0xbf && card <= 0xc1) || card == 0xd5;
        return !practice || first ? 0x20 : 0x19;
    }
    default:
        return 0x10;
    }
}

void Gui_ShowBossName(void)
{
    const int32_t sprite = M_PickBossName();
    if (sprite >= 0) {
        M_ShowArt(sprite);
    }
}

const GUI_PRACTICE_SONG *Gui_GetPracticeSong(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_PracticeSongs); i++) {
        if (g_Session->run.practice_spell_card
            <= m_PracticeSongs[i].last_card) {
            return &m_PracticeSongs[i];
        }
    }
    return nullptr;
}
