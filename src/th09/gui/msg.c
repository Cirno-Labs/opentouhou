#include "th09/gui/msg.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/game_time.h"
#include "th09/gui/state.h"
#include "th09/menu.h"
#include "th09/player.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/sound.h"
#include "th09/stage.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "stg/msg.h"
#include "stg/note.h"
#include "stg/random.h"

#include <stdio.h>
#include <string.h>

#define M_TEXT_SCRIPT 0x700 // the first of text.anm
#define M_FONT_SIZE 24
#define M_TEXT_KEY 0x77
#define M_TEXT_KEY_STEP 7
#define M_TEXT_KEY_STEP_STEP 0x10
#define M_INSTR_HEADER_SIZE 4
#define M_ARGS_SIZE 0xff
#define M_RANDOM_FIRST 210
#define M_RANDOM_COUNT 10
#define M_FACE_COUNT 4
// Story faces' scripts and sprites, for P1 playing Lyrica in the last round.
#define M_STORY_FACE_SPRITE 0x680
#define M_STORY_FACE_SECOND_SPRITE 6
#define M_FACE_SECOND_SPRITE 9
#define M_FACE_SECOND_SCRIPT 4
#define M_NAMEPLATE_SCRIPT 4

typedef struct {
    int32_t time;
    uint8_t opcode;
    int16_t who;
    int16_t index;
    int32_t value;
    int32_t sprites[2];
    char *text; // UTF-8
} M_INSTR;

typedef struct {
    M_INSTR *instrs; // nullptr for a script the file leaves out
    int32_t count;
    int32_t weight; // out of 0x100, for Gui_StartRandomMsg
} M_SCRIPT;

typedef struct {
    M_SCRIPT *scripts;
    int32_t count;
} M_FILE;

static GUI_MSG m_Msg;

const GUI_MSG *const g_GuiMsg = &m_Msg;

static M_FILE m_Files[SIDE_SHARED];

static const uint32_t m_TextColors[M_FACE_COUNT] = {
    0x00e8f0ff,
    0x00f0e8ff,
    0x00e8d0ff,
    0x00d8ffff,
};

// By CHARACTER: the first sprite and the first script of the faces in the
// character's ANM.
static const int32_t m_FaceSprites[CHARACTER_COUNT] = {
    42, 42, 45, 45, 38, 41, 41, 43, 40, 42, 40, 40, 41, 44, 34, 41,
};

static const int32_t m_FaceScripts[CHARACTER_COUNT] = {
    15, 15, 24, 15, 15, 15, 14, 17, 20, 20, 18, 17, 17, 19, 14, 14,
};

// Steps the portraits in this order, the first sprites of two faces
// before their second ones.
static const int32_t m_StepOrder[GUI_MSG_PORTRAIT_COUNT] = {
    0, 2, 1, 3, 4, 6, 5, 7,
};

// Decodes the text at args: each byte is stored xor a key that starts at
// 0x77 and grows by 7, 23, 39 and so on.
static RESULT M_ReadText(
    const uint8_t *const args, const size_t size, M_INSTR *const instr)
{
    char bytes[M_ARGS_SIZE + 1];
    uint8_t key = M_TEXT_KEY;
    uint8_t step = M_TEXT_KEY_STEP;
    size_t length = 0;
    while (true) {
        FAIL_IF(length >= size, "the text runs past its instruction");
        bytes[length] = (char)(args[length] ^ key);
        if (bytes[length] == '\0') {
            break;
        }
        length++;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_TEXT_KEY_STEP_STEP);
    }
    return Cp932_DecodeText(bytes, length, &instr->text);
}

static int32_t M_I32(const uint8_t *const at)
{
    int32_t value = 0;
    memcpy(&value, at, sizeof(value));
    return value;
}

static int16_t M_I16(const uint8_t *const at)
{
    int16_t value = 0;
    memcpy(&value, at, sizeof(value));
    return value;
}

static RESULT M_ReadInstr(READER *const reader, M_INSTR *const instr)
{
    instr->time = Reader_ReadU16(reader);
    instr->opcode = Reader_ReadU8(reader);
    const uint8_t size = Reader_ReadU8(reader);
    uint8_t args[M_ARGS_SIZE + 8] = {};
    Reader_ReadBytes(reader, args, size);
    MUST(Reader_Result(reader));
    switch (instr->opcode) {
    case GUI_MSG_OP_PORTRAIT_SCRIPT:
    case GUI_MSG_OP_PORTRAIT_SPRITE:
        instr->who = M_I16(&args[0]);
        instr->index = M_I16(&args[2]);
        break;
    case GUI_MSG_OP_LINE:
        instr->who = M_I16(&args[0]);
        instr->index = M_I16(&args[2]);
        FAIL_IF(instr->who < 0 || instr->who >= M_FACE_COUNT, "a bad face");
        FAIL_IF(instr->index < 0 || instr->index >= 2, "a bad line");
        MUST(M_ReadText(&args[4], size < 4 ? 0 : size - 4u, instr));
        break;
    case GUI_MSG_OP_TEXT:
        MUST(M_ReadText(args, size, instr));
        break;
    case GUI_MSG_OP_INTERRUPT:
        instr->who = M_I16(&args[0]);
        instr->value = args[2];
        break;
    case GUI_MSG_OP_SPEAKER:
    case GUI_MSG_OP_SPEAKER_SPRITE:
        instr->who = (int16_t)M_I32(&args[0]);
        instr->sprites[0] = M_I32(&args[4]);
        instr->sprites[1] = M_I32(&args[8]);
        break;
    case GUI_MSG_OP_SKIPPABLE:
    case GUI_MSG_OP_TEXT_BOX:
    case GUI_MSG_OP_SET_SPEAKER:
        instr->value = args[0];
        break;
    default:
        instr->value = M_I32(&args[0]);
        break;
    }
    FAIL_IF(
        (instr->opcode == GUI_MSG_OP_PORTRAIT_SCRIPT
         || instr->opcode == GUI_MSG_OP_PORTRAIT_SPRITE
         || instr->opcode == GUI_MSG_OP_INTERRUPT)
            && (instr->who < 0 || instr->who >= M_FACE_COUNT),
        "a bad face");
    FAIL_IF(
        instr->opcode == GUI_MSG_OP_ENTER
            && (instr->value < SIDE_P1 || instr->value > SIDE_P2),
        "a bad side");
    FAIL_IF(
        instr->opcode == GUI_MSG_OP_SET_SPEAKER && instr->value >= M_FACE_COUNT,
        "a bad face");
    return OK;
}

static void M_FreeScript(M_SCRIPT *const script)
{
    for (int32_t i = 0; i < script->count; i++) {
        Mem_Free(script->instrs[i].text);
    }
    Mem_Free(script->instrs);
    script->instrs = nullptr;
    script->count = 0;
}

static void M_FreeFile(M_FILE *const file)
{
    for (int32_t i = 0; i < file->count; i++) {
        M_FreeScript(&file->scripts[i]);
    }
    Mem_Free(file->scripts);
    memset(file, 0, sizeof(*file));
}

// Reads a script from offset up to and with its GUI_MSG_OP_END.
static RESULT M_ReadScript(
    READER *const reader, const uint32_t offset, M_SCRIPT *const script)
{
    Reader_Seek(reader, offset);
    while (true) {
        MUST(Reader_Result(reader));
        FAIL_IF(
            Reader_Remaining(reader) < M_INSTR_HEADER_SIZE,
            "a script runs past the file");
        const size_t count = (size_t)script->count + 1;
        script->instrs = Mem_ReallocArr(script->instrs, count, sizeof(M_INSTR));
        M_INSTR *const instr = &script->instrs[script->count];
        memset(instr, 0, sizeof(*instr));
        script->count++;
        MUST(M_ReadInstr(reader, instr));
        if (instr->opcode == GUI_MSG_OP_END) {
            return OK;
        }
    }
}

static RESULT M_Parse(READER *const reader, M_FILE *const file)
{
    const int32_t count = Reader_ReadI32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(
        count < 0 || (size_t)count * 8 > Reader_Remaining(reader),
        "a bad script count");
    file->scripts = Mem_AllocArrZ((size_t)count, sizeof(M_SCRIPT));
    file->count = count;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(reader, 4 + (size_t)i * 8);
        const uint32_t offset = Reader_ReadU32(reader);
        file->scripts[i].weight = Reader_ReadI32(reader);
        if (offset != 0) {
            MUST(
                M_ReadScript(reader, offset, &file->scripts[i]), "script %d",
                i);
        }
    }
    return OK;
}

static RESULT M_LoadFile(const char *const path, M_FILE *const file)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = M_Parse(&reader, file);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        M_FreeFile(file);
    }
    MUST(result, "%s", path);
    return OK;
}

RESULT Gui_LoadMsg(void)
{
    Gui_FreeMsg();
    char path[32];
    if (g_Session->run.mode != SESSION_MODE_MATCH) {
        snprintf(
            path, sizeof(path), "pl%02d.msg",
            (int)g_Session->run.characters[SIDE_P1]);
        return M_LoadFile(path, &m_Files[SIDE_P1]);
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        snprintf(
            path, sizeof(path), "pl%02d_match.msg",
            (int)g_Session->run.characters[side]);
        const RESULT result = M_LoadFile(path, &m_Files[side]);
        if (!IS_OK(result)) {
            Gui_FreeMsg();
            return result;
        }
    }
    return OK;
}

void Gui_FreeMsg(void)
{
    M_FreeFile(&m_Files[SIDE_P1]);
    M_FreeFile(&m_Files[SIDE_P2]);
    memset(&m_Msg, 0, sizeof(m_Msg));
    m_Msg.script = GUI_MSG_NONE;
}

static const M_FILE *M_File(const SIDE_ID side)
{
    return &m_Files[g_Session->run.mode == SESSION_MODE_MATCH ? side : 0];
}

static void M_RenderLine(
    ANM_VM *const vm, const int32_t face, const char *const text)
{
    Result_Log(
        Anm_RenderText(vm, m_TextColors[face], 0, "%s", text),
        LOG_LEVEL_WARNING);
}

static void M_Start(const SIDE_ID side, const int32_t index)
{
    const M_FILE *const file = M_File(side);
    ASSERT(index >= 0 && index < file->count);
    ASSERT(file->scripts[index].instrs != nullptr);
    memset(&m_Msg, 0, sizeof(m_Msg));
    m_Msg.side = side;
    m_Msg.script = index;
    m_Msg.lines[0].script_index = -1;
    m_Msg.lines[1].script_index = -1;
    m_Msg.skippable = true;
    m_Msg.min_wait_frames = 6;
    m_Msg.text_box_shown = true;
    m_Msg.new_page = true;
    m_Msg.active_portrait = -1;
    for (int32_t i = 0; i < GUI_MSG_LINE_COUNT; i++) {
        Anm_StartScript(&m_Msg.lines[i], M_TEXT_SCRIPT + i);
        m_Msg.lines[i].font_width = M_FONT_SIZE;
        m_Msg.lines[i].font_height = M_FONT_SIZE;
        M_RenderLine(&m_Msg.lines[i], 0, " ");
    }
}

void Gui_StartMsg(const SIDE_ID side, const int32_t index)
{
    M_Start(side, index);
}

// Draws a script among count from first by weight. Returns -1 when the
// draw passes every script.
static int32_t M_Draw(
    const M_FILE *const file, const int32_t first, const int32_t count)
{
    int32_t roll = Random_U16InRange(0x100);
    for (int32_t i = first; i < first + count && i < file->count; i++) {
        if (file->scripts[i].instrs == nullptr) {
            continue;
        }
        if (roll < file->scripts[i].weight) {
            return i;
        }
        roll -= file->scripts[i].weight;
    }
    return -1;
}

void Gui_StartRandomMsg(const SIDE_ID side)
{
    const M_FILE *const file = M_File(side);
    const int32_t first = g_Session->run.characters[1 - side] * 10;
    int32_t index = M_Draw(file, first, 10);
    if (index < 0) {
        index = M_Draw(file, M_RANDOM_FIRST, M_RANDOM_COUNT);
    }
    if (index < 0) {
        index = M_RANDOM_FIRST;
    }
    M_Start(side, index);
}

bool Gui_IsMsgRunning(void)
{
    return m_Msg.script >= 0;
}

static bool M_SkipHeld(void)
{
    return m_Msg.skippable
        && (g_SystemMatchButtons->word & BUTTONS_MASK_skip) != 0;
}

// Maps a face of the script to the screen: faces 0 and 1 swap in a script
// of P2's file.
static int32_t M_Face(const int32_t who)
{
    if (who >= 2 || m_Msg.side == SIDE_P1) {
        return who;
    }
    return 1 - who;
}

static void M_SetFaceSprite(const int32_t face, const int32_t sprite)
{
    ANM_VM *const portraits = &m_Msg.portraits[face * 2];
    if (face >= 2) {
        Anm_SetSprite(&portraits[0], M_STORY_FACE_SPRITE + sprite);
        Anm_SetSprite(
            &portraits[1],
            M_STORY_FACE_SPRITE + sprite + M_STORY_FACE_SECOND_SPRITE);
        return;
    }
    const int32_t first = PLAYER_FIRST_SPRITE(face)
        + m_FaceSprites[g_Session->run.characters[face]] + sprite;
    Anm_SetSprite(&portraits[0], first);
    Anm_SetSprite(&portraits[1], first + M_FACE_SECOND_SPRITE);
}

static void M_Speak(const int32_t face)
{
    if (m_Msg.active_portrait != face) {
        for (int32_t i = 0; i < M_FACE_COUNT; i++) {
            if (i != face) {
                m_Msg.portraits[i * 2].pending_interrupt = 4;
                m_Msg.portraits[i * 2 + 1].pending_interrupt = 4;
            }
        }
    }
    m_Msg.portraits[face * 2].pending_interrupt = 3;
    m_Msg.portraits[face * 2 + 1].pending_interrupt = 3;
    m_Msg.active_portrait = face;
    m_Msg.speaker = face;
}

static void M_RunSpeaker(const M_INSTR *const instr)
{
    if (instr->who < 0) {
        for (int32_t i = 0; i < 4; i++) {
            m_Msg.portraits[i].pending_interrupt = 4;
        }
        m_Msg.new_page = true;
        return;
    }
    M_Speak(M_Face(instr->who));
    if (instr->sprites[0] >= 0) {
        M_SetFaceSprite(m_Msg.side, instr->sprites[0]);
    }
    if (instr->sprites[1] >= 0) {
        M_SetFaceSprite(1 - m_Msg.side, instr->sprites[1]);
    }
    m_Msg.new_page = true;
}

static void M_RunSpeakerSprite(const M_INSTR *const instr)
{
    const int32_t face = M_Face(instr->who);
    M_Speak(face);
    if (instr->sprites[0] >= 0) {
        M_SetFaceSprite(face, instr->sprites[0]);
    }
    m_Msg.new_page = true;
}

static void M_RunPortraitScript(const M_INSTR *const instr)
{
    const int32_t face = M_Face(instr->who);
    ANM_VM *const portraits = &m_Msg.portraits[face * 2];
    int32_t first = M_STORY_FACE_SPRITE + face;
    if (face < 2) {
        first = PLAYER_FIRST_SPRITE(face)
            + m_FaceScripts[g_Session->run.characters[face]] + face;
    }
    Anm_StartScript(&portraits[0], first);
    Anm_StartScript(&portraits[1], first + M_FACE_SECOND_SCRIPT);
}

static void M_WriteLine(
    const int32_t line, const int32_t face, const char *const text)
{
    // The original's third text slot aliases its nameplate sprite.
    ANM_VM *const vm =
        line == GUI_MSG_LINE_COUNT ? &m_Msg.nameplate : &m_Msg.lines[line];
    Anm_StartScript(vm, M_TEXT_SCRIPT + line);
    vm->font_width = M_FONT_SIZE;
    vm->font_height = M_FONT_SIZE;
    const char *shown = text;
    if (shown[0] == MSG_REMOVES_NOTE) {
        Note_Remove();
        shown++;
    }
    M_RenderLine(vm, face, shown);
    m_Msg.wait_frames = 0;
}

static void M_BlankLine(const int32_t face)
{
    if (m_Msg.lines[1].script_index >= 0) {
        M_RenderLine(&m_Msg.lines[1], face, " ");
    }
}

static void M_PlaySong(const int32_t id)
{
    if (id < 0) {
        Sound_StopMusic();
        return;
    }
    // A match plays its stage's song in place of the script's.
    const bool match = g_Session->run.mode == SESSION_MODE_MATCH;
    const int32_t song = match ? g_Session->story.opponent->bgm : id;
    Menu_PlayMusic(song);
    const SOUND_PIECE *const piece = Sound_FindPiece(song);
    if (piece != nullptr) {
        Gui_ShowSong(piece->gui_index);
    }
}

static GUI_NEXT M_NextScene(void)
{
    if (g_Session->run.mode == SESSION_MODE_MATCH) {
        return GUI_NEXT_MATCH_OVER;
    }
    if (g_Session->run.mode == SESSION_MODE_STORY && m_Msg.side != SIDE_P1) {
        return GUI_NEXT_CONTINUE;
    }
    return GUI_NEXT_STAGE;
}

typedef enum {
    M_RUN_WAITING, // the timer reached no further instruction
    M_RUN_ENDED,
    M_RUN_HALTED, // the timer stops at the instruction
} M_RUN;

// Runs a frame of a wait. Returns whether the wait ended.
static bool M_Wait(const int32_t frames)
{
    if (M_SkipHeld()) {
        return true;
    }
    const bool pressed =
        (g_SystemMatchButtons->pressed & BUTTONS_MASK_shoot) != 0;
    if (pressed && m_Msg.wait_frames >= m_Msg.min_wait_frames) {
        m_Msg.new_page = true;
        m_Msg.min_wait_frames = 8;
        return true;
    }
    if (m_Msg.wait_frames >= frames) {
        m_Msg.new_page = true;
        m_Msg.min_wait_frames = 30;
        return true;
    }
    m_Msg.wait_frames++;
    return false;
}

// Returns the first script of P2's nameplate.
static int32_t M_NameplateScript(void)
{
    const int32_t character = g_Session->run.characters[SIDE_P2];
    return PLAYER_FIRST_SPRITE(SIDE_P2)
        + g_PlayerCharacters[character]->hud_script + M_NAMEPLATE_SCRIPT;
}

static M_RUN M_RunInstrs(GUI_NEXT *const next)
{
    const M_SCRIPT *const script = &M_File(m_Msg.side)->scripts[m_Msg.script];
    while (true) {
        ASSERT(m_Msg.pc < script->count);
        const M_INSTR *const instr = &script->instrs[m_Msg.pc];
        if (m_Msg.timer.current < instr->time) {
            return M_RUN_WAITING;
        }
        switch (instr->opcode) {
        case GUI_MSG_OP_END:
            m_Msg.script = GUI_MSG_NONE;
            return M_RUN_ENDED;
        case GUI_MSG_OP_ENTER:
            Player_Enter((SIDE_ID)instr->value);
            break;
        case GUI_MSG_OP_SPEAKER:
            M_RunSpeaker(instr);
            break;
        case GUI_MSG_OP_SPEAKER_SPRITE:
            M_RunSpeakerSprite(instr);
            break;
        case GUI_MSG_OP_SET_SPEAKER:
            m_Msg.new_page = true;
            m_Msg.speaker = instr->value;
            break;
        case GUI_MSG_OP_PORTRAIT_SCRIPT:
            M_RunPortraitScript(instr);
            break;
        case GUI_MSG_OP_PORTRAIT_SPRITE:
            M_SetFaceSprite(M_Face(instr->who), instr->index);
            break;
        case GUI_MSG_OP_LINE:
            if (instr->index == 0) {
                M_BlankLine(instr->who);
            }
            M_WriteLine(instr->index, instr->who, instr->text);
            break;
        case GUI_MSG_OP_TEXT:
            if (m_Msg.new_page) {
                M_BlankLine(m_Msg.speaker);
                m_Msg.next_line = 0;
            }
            ASSERT(m_Msg.next_line <= GUI_MSG_LINE_COUNT);
            M_WriteLine(m_Msg.next_line, m_Msg.speaker, instr->text);
            m_Msg.new_page = false;
            m_Msg.next_line++;
            break;
        case GUI_MSG_OP_WAIT:
            if (!M_Wait(instr->value)) {
                return M_RUN_HALTED;
            }
            break;
        case GUI_MSG_OP_INTERRUPT:
            m_Msg.portraits[instr->who * 2].pending_interrupt =
                (int16_t)instr->value;
            m_Msg.portraits[instr->who * 2 + 1].pending_interrupt =
                (int16_t)instr->value;
            break;
        case GUI_MSG_OP_RELEASE_TIMELINE:
            m_Msg.timeline_release++;
            break;
        case GUI_MSG_OP_SONG:
            M_PlaySong(instr->value);
            break;
        case GUI_MSG_OP_NAMEPLATE:
            Anm_StartScript(&m_Msg.nameplate, M_NameplateScript());
            m_Msg.wait_frames = 0;
            break;
        case GUI_MSG_OP_ROUND_BONUS:
            Gui_ScoreRoundBonus();
            Sound_FadeOutMusic(4.0f);
            break;
        case GUI_MSG_OP_HALT:
            return M_RUN_HALTED;
        case GUI_MSG_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(4.0f);
            break;
        case GUI_MSG_OP_FADE_OUT_SCREEN:
            ScreenEffect_FadeOutScreen(300, 0x00ffffff);
            break;
        case GUI_MSG_OP_NEXT_SCENE:
            *next = M_NextScene();
            return M_RUN_HALTED;
        case GUI_MSG_OP_SKIPPABLE:
            m_Msg.skippable = instr->value != 0;
            break;
        case GUI_MSG_OP_TEXT_BOX:
            m_Msg.text_box_shown = instr->value != 0;
            break;
        case GUI_MSG_OP_OPEN_BOX:
            m_Msg.box_frames = 1;
            break;
        case GUI_MSG_OP_ROUND_SIGN:
            Gui_StartRoundSign();
            break;
        case GUI_MSG_OP_STAGE_LABEL:
            Stage_JumpToLabel(SIDE_P1, instr->value);
            Stage_JumpToLabel(SIDE_P2, instr->value);
            break;
        default:
            break;
        }
        m_Msg.pc++;
    }
}

GUI_NEXT Gui_RunMsg(void)
{
    GUI_NEXT next = GUI_NEXT_NONE;
    if (m_Msg.script < 0) {
        return next;
    }
    if (m_Msg.timeline_release > 0) {
        m_Msg.timeline_release--;
    }
    const M_SCRIPT *const script = &M_File(m_Msg.side)->scripts[m_Msg.script];
    if (M_SkipHeld()) {
        Timer_Set(&m_Msg.timer, script->instrs[m_Msg.pc].time);
    }
    switch (M_RunInstrs(&next)) {
    case M_RUN_ENDED:
        return next;
    case M_RUN_WAITING:
        Timer_TickAt(&m_Msg.timer, GameTime_GetSpeed());
        break;
    case M_RUN_HALTED:
        break;
    }
    for (int32_t i = 0; i < GUI_MSG_PORTRAIT_COUNT; i++) {
        Anm_Step(&m_Msg.portraits[m_StepOrder[i]]);
    }
    Anm_StepVms(m_Msg.lines, GUI_MSG_LINE_COUNT);
    Anm_Step(&m_Msg.nameplate);
    if (m_Msg.timer.current < GUI_MSG_BOX_FRAMES && M_SkipHeld()) {
        Timer_Set(&m_Msg.timer, GUI_MSG_BOX_FRAMES);
    }
    if (m_Msg.box_frames >= 1) {
        if (m_Msg.box_frames < GUI_MSG_BOX_FRAMES && M_SkipHeld()) {
            Timer_Set(&m_Msg.timer, GUI_MSG_BOX_FRAMES);
        }
        m_Msg.box_frames++;
    }
    return next;
}
