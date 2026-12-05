#include "th06/gui/gui.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/effect.h"
#include "th06/files.h"
#include "th06/game_time.h"
#include "th06/gui/draw.h"
#include "th06/gui/text_image.h"
#include "th06/scene.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"
#include "th06/strings.h"

#include "core/base/arena.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/json.h"
#include "core/vfs.h"
#include "shell/game.h"
#include "stg/chain.h"
#include "stg/note.h"
#include "stg/script_diff.h"
#include "stg/translation.h"

#include <string.h>

#define M_CALC_PRIORITY 12
#define M_FRONT_SLOT 0xd
#define M_LOADING_SLOT 0xe
#define M_FACE_SLOT 0xf
#define M_FACE_COUNT 3
#define M_STAGE_FACE_SLOT 0x12
#define M_STAGE_FACE_COUNT 3
#define M_FRONT_SCRIPT 0x600
#define M_LOADING_SCRIPT 0x619
#define M_PLAYER_PORTRAIT 0x4a0
#define M_BOSS_PORTRAIT_SCRIPT 0x4a2
#define M_BOSS_PORTRAIT_SPRITE 0x4a8
#define M_BOMB_PORTRAIT_SCRIPT 0x4a1
#define M_SPELL_PORTRAIT_SCRIPT 0x4a3
#define M_SPELL_PORTRAIT_SPRITE 0x4a8
#define M_STAGE_NAME_SCRIPT 0x700
#define M_SONG_NAME_SCRIPT 0x701
#define M_NAMEPLATE_SCRIPT 0x704
#define M_BOMB_NAME_SCRIPT 0x706
#define M_SPELL_NAME_SCRIPT 0x707
#define M_NAME_FONT_SIZE 15
#define M_BANNER_FONT_SIZE 15
#define M_SONG_FONT_SIZE 16
#define M_LINE_FONT_SIZE 15
#define M_SHOOT_WAIT_FRAMES 8
#define M_BOX_OPEN_FRAMES 60
#define M_BONUS_POPUP_FRAMES 250
#define M_FULL_POWER_POPUP_FRAMES 180
#define M_SPELL_BONUS_POPUP_FRAMES 280
#define M_DIFF_ARENA_CAPACITY (16 * 1024 * 1024)

// Tells how a frame of the dialogue script ended.
typedef enum {
    M_RUN_ENDED,
    M_RUN_WAITING, // the next instruction is not due yet
    M_RUN_HALTED, // an instruction holds the script and its timer
} M_RUN;

typedef struct {
    const char *faces[M_STAGE_FACE_COUNT];
    const char *msg;
} M_STAGE_FILES;

static GUI m_Gui;
const GUI *const g_Gui = &m_Gui;

static const int32_t m_FaceFirstSprites[M_FACE_COUNT] = { 0x4a0, 0x4a2, 0x4a4 };
static const char *const m_Faces[][M_FACE_COUNT] = {
    { "data/face00a.anm", "data/face00b.anm", "data/face00c.anm" },
    { "data/face01a.anm", "data/face01b.anm", "data/face01c.anm" },
};

static const uint32_t m_TextColors[MSG_SIDE_COUNT] = { 0xe8f0ff, 0xffe8f0 };

static const int32_t m_StageFaceFirstSprites[M_STAGE_FACE_COUNT] = {
    0x4a8,
    0x4aa,
    0x4ab,
};

// Holds the files of stages 1 to 6, then those of every other stage.
// clang-format off
static const M_STAGE_FILES m_StageFiles[] = {
    { { "data/face03a.anm", "data/face03b.anm" }, "data/msg1.dat" },
    { { "data/face05a.anm" }, "data/msg2.dat" },
    { { "data/face06a.anm", "data/face06b.anm" }, "data/msg3.dat" },
    { { "data/face08a.anm", "data/face08b.anm" }, "data/msg4.dat" },
    { { "data/face09a.anm", "data/face09b.anm" }, "data/msg5.dat" },
    { { "data/face09b.anm", "data/face10a.anm", "data/face10b.anm" }, "data/msg6.dat" },
    { { "data/face08a.anm", "data/face12a.anm", "data/face12b.anm" }, "data/msg7.dat" },
};
// clang-format on

static const MSG_LIMITS m_MsgLimits = {
    .last_op = MSG_OP_SKIPPABLE,
    .song_count = STAGE_SONG_COUNT,
};

static MSG_FILE m_Msg;
static CHAIN_ELEM m_CalcElem;

// Returns the title of the song of stage, or original. song 0 is the
// stage's theme and 1 its boss theme, which are the tracks stage * 2 and
// stage * 2 + 1.
static const char *M_GetSongName(
    const int32_t stage, const int32_t song, const char *const original)
{
    if (song < 0 || song > 1) {
        return original;
    }
    return Translation_GetTheme(stage * 2 + song, original);
}

static void M_FreeMsg(void)
{
    Msg_Free(&m_Msg);
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        m_Gui.msg.line_texts[i] = nullptr;
        m_Gui.msg.nameplate_texts[i] = nullptr;
    }
}

static void M_PatchMsg(const char *const path)
{
    ARENA arena;
    Arena_Init(&arena, "dialogue jdiff", M_DIFF_ARENA_CAPACITY);
    const JSON_VALUE *const diff =
        Files_LoadDiff(path, Arena_Allocator(&arena));
    ScriptDiff_ApplyMsg(
        m_Msg.scripts, m_Msg.count, diff,
        (MSG_DIFF_FORMAT) {
            .line = MSG_OP_LINE,
            .nameplate = MSG_OP_NAMEPLATE,
            .line_count = MSG_LINE_COUNT,
            .is_final = Msg_IsFinalOp,
        });
    Arena_Free(&arena);
}

static RESULT M_LoadMsg(const char *const path)
{
    M_FreeMsg();
    READER reader;
    MUST(Vfs_Open(Shell_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = Msg_Read(&reader, &m_MsgLimits, &m_Msg);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    M_PatchMsg(path);
    m_Gui.msg.script = -1;
    m_Gui.msg.pc = 0;
    return OK;
}

static const M_STAGE_FILES *M_GetStageFiles(void)
{
    const int32_t stage = g_Session->run.stage;
    if (stage >= STAGE_1 && stage <= STAGE_6) {
        return &m_StageFiles[stage - 1];
    }
    return &m_StageFiles[6];
}

static void M_UpdatePopup(
    GUI_POPUP *const popup, const int32_t frames, const bool slide)
{
    if (!popup->shown) {
        return;
    }
    if (slide) {
        popup->pos.x = popup->timer.current < 30
            ? (float)popup->timer.current * -312.0f / 30.0f + 416.0f
            : 104.0f;
    }
    if (popup->timer.current >= frames) {
        popup->shown = false;
    }
    Timer_Tick(&popup->timer);
}

static void M_UpdateInterface(void)
{
    Gui_StepHud();
    Anm_Step(&m_Gui.banners.stage_name);
    Anm_Step(&m_Gui.banners.song_name);
    Anm_Step(&m_Gui.banners.bomb_portrait);
    Anm_Step(&m_Gui.banners.bomb_name);
    Anm_Step(&m_Gui.banners.spell_portrait);
    Anm_Step(&m_Gui.banners.spell_name);
    if (m_Gui.loading.sprite >= 0 && Anm_Step(&m_Gui.loading)) {
        m_Gui.loading.sprite = -1;
    }
    M_UpdatePopup(&m_Gui.popups.bonus, M_BONUS_POPUP_FRAMES, true);
    M_UpdatePopup(&m_Gui.popups.full_power, M_FULL_POWER_POPUP_FRAMES, true);
    M_UpdatePopup(&m_Gui.popups.spell_bonus, M_SPELL_BONUS_POPUP_FRAMES, false);
}

static bool M_SkipHeld(void)
{
    return m_Gui.msg.skippable && g_Buttons->held.skip;
}

static void M_NextScene(void)
{
    Session_ShowScore();
    if (g_Session->run.in_practice) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else if (
        g_Session->run.stage < STAGE_5
        || (g_Session->run.difficulty != DIFFICULTY_EASY
            && g_Session->run.stage == STAGE_5)) {
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    } else if (g_Session->run.in_replay) {
        Scene_Notify(SCENE_EVENT_REPLAY_END);
    } else if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
        Session_MarkCleared();
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else {
        Scene_Notify(SCENE_EVENT_GAME_CLEAR);
    }
}

static void M_ShowLine(const MSG_INSTR *const instr)
{
    if (instr->index == 0 && m_Gui.msg.lines[1].script_index >= 0) {
        m_Gui.msg.line_texts[1] = " ";
        Result_Log(
            Anm_RenderText(
                &m_Gui.msg.lines[1], m_TextColors[instr->who], 0, "%s", " "),
            LOG_LEVEL_WARNING);
    }
    ANM_VM *const line = &m_Gui.msg.lines[instr->index];
    Anm_StartScript(line, instr->index + GUI_LINE_SCRIPT);
    line->font_height = M_LINE_FONT_SIZE;
    line->font_width = line->font_height;
    m_Gui.msg.line_texts[instr->index] = instr->text;
    if (instr->removes_note) {
        Note_Remove();
    }
    Result_Log(
        Anm_RenderText(line, m_TextColors[instr->who], 0, "%s", instr->text),
        LOG_LEVEL_WARNING);
    m_Gui.msg.wait_frames = 0;
}

// Returns whether the wait of instr holds the script this frame. The
// shoot button ends it only after 8 frames, and only on the frame it is
// pressed.
static bool M_Waits(const MSG_INSTR *const instr)
{
    if (M_SkipHeld()
        || (g_Buttons->pressed.shoot
            && m_Gui.msg.wait_frames >= M_SHOOT_WAIT_FRAMES)) {
        return false;
    }
    if (m_Gui.msg.wait_frames >= instr->value) {
        return false;
    }
    m_Gui.msg.wait_frames++;
    return true;
}

static M_RUN M_RunInstrs(void)
{
    const MSG_SCRIPT *const script = &m_Msg.scripts[m_Gui.msg.script];
    if (M_SkipHeld()) {
        Timer_Set(&m_Gui.msg.timer, script->instrs[m_Gui.msg.pc].time);
    }
    while (true) {
        const MSG_INSTR *const instr = &script->instrs[m_Gui.msg.pc];
        const bool boss = instr->who != 0;
        if (m_Gui.msg.timer.current < instr->time) {
            return M_RUN_WAITING;
        }
        switch (instr->opcode) {
        case MSG_OP_END:
            m_Gui.msg.script = -1;
            return M_RUN_ENDED;
        case MSG_OP_PORTRAIT_SCRIPT:
            Anm_StartScript(
                &m_Gui.msg.portraits[instr->who],
                instr->index
                    + (boss ? M_BOSS_PORTRAIT_SCRIPT : M_PLAYER_PORTRAIT));
            break;
        case MSG_OP_PORTRAIT_SPRITE:
            Anm_SetSprite(
                &m_Gui.msg.portraits[instr->who],
                instr->index
                    + (boss ? M_BOSS_PORTRAIT_SPRITE : M_PLAYER_PORTRAIT));
            break;
        case MSG_OP_LINE:
            M_ShowLine(instr);
            break;
        case MSG_OP_WAIT:
            if (M_Waits(instr)) {
                return M_RUN_HALTED;
            }
            break;
        case MSG_OP_INTERRUPT:
            if (instr->who < MSG_SIDE_COUNT) {
                m_Gui.msg.portraits[instr->who].pending_interrupt =
                    instr->index;
            } else {
                m_Gui.msg.lines[instr->who - MSG_SIDE_COUNT].pending_interrupt =
                    instr->index;
            }
            break;
        case MSG_OP_RELEASE_TIMELINE:
            m_Gui.msg.timeline_release++;
            break;
        case MSG_OP_SONG:
            Gui_ShowBossSongImage(g_Session->run.stage);
            Anm_StartScript(&m_Gui.banners.song_name, M_SONG_NAME_SCRIPT);
            m_Gui.banners.song_name.font_width = M_SONG_FONT_SIZE;
            m_Gui.banners.song_name.font_height = M_SONG_FONT_SIZE;
            m_Gui.banners.song = instr->value;
            if (instr->value >= 0 && instr->value < STAGE_SONG_COUNT
                && g_Stage->data.song_names[instr->value] != nullptr
                && !Gui_TextImageReplaces(M_SONG_NAME_SCRIPT)) {
                Result_Log(
                    Anm_RenderTextRightAligned(
                        &m_Gui.banners.song_name, 0xe0ffff, 0,
                        g_Strings[STRING_SONG_NAME_FORMAT],
                        M_GetSongName(
                            g_Session->run.stage, instr->value,
                            g_Stage->data.song_names[instr->value])),
                    LOG_LEVEL_WARNING);
            }
            if (g_Stage->data.song_paths[instr->value] != nullptr) {
                Sound_PlayMusic(g_Stage->data.song_paths[instr->value]);
            }
            break;
        case MSG_OP_NAMEPLATE: {
            ANM_VM *const nameplate = &m_Gui.msg.nameplates[instr->index];
            Anm_StartScript(nameplate, instr->index + M_NAMEPLATE_SCRIPT);
            m_Gui.msg.nameplate_texts[instr->index] = instr->text;
            if (!Gui_TextImageReplaces(M_NAMEPLATE_SCRIPT)) {
                if (instr->removes_note) {
                    Note_Remove();
                }
                Result_Log(
                    Anm_RenderTextRightAligned(
                        nameplate, m_TextColors[instr->who], 0, "%s",
                        instr->text),
                    LOG_LEVEL_WARNING);
            }
            m_Gui.msg.wait_frames = 0;
            break;
        }
        case MSG_OP_STAGE_CLEAR:
            Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
            if (g_Session->run.stage < STAGE_6) {
                Anm_StartScript(&m_Gui.loading, M_LOADING_SCRIPT);
            } else {
                Session_EndExtends();
            }
            break;
        case MSG_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(4.0f);
            break;
        case MSG_OP_HALT:
            return M_RUN_HALTED;
        case MSG_OP_NEXT_SCENE:
            M_NextScene();
            return M_RUN_HALTED;
        case MSG_OP_SKIPPABLE:
            m_Gui.msg.skippable = instr->value != 0;
            break;
        default:
            break;
        }
        m_Gui.msg.pc++;
    }
}

static void M_RunMsg(void)
{
    if (m_Gui.msg.script < 0) {
        return;
    }
    if (m_Gui.msg.timeline_release > 0) {
        m_Gui.msg.timeline_release--;
    }
    switch (M_RunInstrs()) {
    case M_RUN_ENDED:
        return;
    case M_RUN_WAITING:
        Timer_Tick(&m_Gui.msg.timer);
        break;
    case M_RUN_HALTED:
        break;
    }
    for (int32_t i = 0; i < MSG_SIDE_COUNT; i++) {
        Anm_Step(&m_Gui.msg.portraits[i]);
    }
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        Anm_Step(&m_Gui.msg.lines[i]);
    }
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        Anm_Step(&m_Gui.msg.nameplates[i]);
    }
    if (m_Gui.msg.timer.current < M_BOX_OPEN_FRAMES && M_SkipHeld()) {
        Timer_Set(&m_Gui.msg.timer, M_BOX_OPEN_FRAMES);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (GameTime_IsFrozen()) {
        return CHAIN_CONTINUE;
    }
    M_UpdateInterface();
    M_RunMsg();
    return CHAIN_CONTINUE;
}

static bool M_KeepsInterface(void)
{
    return g_Session->run.stage_cleared;
}

static RESULT M_LoadInterface(void)
{
    MUST(Anm_Load(M_FRONT_SLOT, "data/front.anm", M_FRONT_SCRIPT));
    MUST(Anm_Load(M_LOADING_SLOT, "data/loading.anm", M_LOADING_SCRIPT));
    m_Gui.loading.sprite = -1;
    const uint8_t character = g_Session->run.character;
    if (character < ARRAY_SIZE(m_Faces)) {
        for (int32_t i = 0; i < M_FACE_COUNT; i++) {
            MUST(Anm_Load(
                M_FACE_SLOT + i, m_Faces[character][i], m_FaceFirstSprites[i]));
        }
    }
    return OK;
}

static RESULT M_LoadStage(void)
{
    const M_STAGE_FILES *const files = M_GetStageFiles();
    for (int32_t i = 0; i < M_STAGE_FACE_COUNT && files->faces[i] != nullptr;
         i++) {
        MUST(Anm_Load(
            M_STAGE_FACE_SLOT + i, files->faces[i],
            m_StageFaceFirstSprites[i]));
    }
    return M_LoadMsg(files->msg);
}

static void M_StopBanner(ANM_VM *const vm)
{
    vm->script = nullptr;
    vm->shown = false;
}

static void M_StartBanners(void)
{
    m_Gui.boss.present = false;
    m_Gui.boss.health = 0.0f;
    Anm_StartScript(&m_Gui.banners.bomb_portrait, M_BOMB_PORTRAIT_SCRIPT);
    Anm_StartScript(&m_Gui.banners.spell_portrait, M_SPELL_PORTRAIT_SCRIPT);
    Anm_StartScript(&m_Gui.banners.bomb_name, M_BOMB_NAME_SCRIPT);
    Anm_StartScript(&m_Gui.banners.spell_name, M_SPELL_NAME_SCRIPT);
    Gui_StartStageBars();
    M_StopBanner(&m_Gui.banners.bomb_portrait);
    M_StopBanner(&m_Gui.banners.bomb_name);
    M_StopBanner(&m_Gui.banners.spell_portrait);
    M_StopBanner(&m_Gui.banners.spell_name);
    m_Gui.banners.bomb_name.font_width = M_NAME_FONT_SIZE;
    m_Gui.banners.bomb_name.font_height = M_NAME_FONT_SIZE;
    m_Gui.banners.spell_name.font_width = M_NAME_FONT_SIZE;
    m_Gui.banners.spell_name.font_height = M_NAME_FONT_SIZE;
    Gui_ShowStageImages(g_Session->run.stage);
    Anm_StartScript(&m_Gui.banners.stage_name, M_STAGE_NAME_SCRIPT);
    Anm_StartScript(&m_Gui.banners.song_name, M_SONG_NAME_SCRIPT);
    m_Gui.banners.song_name.font_width = M_SONG_FONT_SIZE;
    m_Gui.banners.song_name.font_height = M_SONG_FONT_SIZE;
    if (g_Stage->data.name != nullptr
        && !Gui_TextImageReplaces(M_STAGE_NAME_SCRIPT)) {
        Result_Log(
            Anm_RenderTextCentered(
                &m_Gui.banners.stage_name, 0xe0ffff, 0, "%s",
                Translation_GetStageName(
                    g_Session->run.stage, g_Stage->data.name)),
            LOG_LEVEL_WARNING);
    }
    if (g_Stage->data.song_names[0] != nullptr
        && !Gui_TextImageReplaces(M_SONG_NAME_SCRIPT)) {
        Result_Log(
            Anm_RenderTextRightAligned(
                &m_Gui.banners.song_name, 0xe0ffff, 0,
                g_Strings[STRING_SONG_NAME_FORMAT],
                M_GetSongName(
                    g_Session->run.stage, 0, g_Stage->data.song_names[0])),
            LOG_LEVEL_WARNING);
    }
    m_Gui.banners.song = 0;
    m_Gui.msg.script = -1;
    m_Gui.popups.bonus.shown = false;
    m_Gui.popups.full_power.shown = false;
    m_Gui.popups.spell_bonus.shown = false;
}

static void M_Release(void)
{
    for (int32_t i = 0; i < M_STAGE_FACE_COUNT; i++) {
        Anm_Free(M_STAGE_FACE_SLOT + i);
    }
    M_FreeMsg();
    Gui_FreeTextImages();
    if (!M_KeepsInterface()) {
        Anm_Free(M_FRONT_SLOT);
        Anm_Free(M_LOADING_SLOT);
        for (int32_t i = 0; i < M_FACE_COUNT; i++) {
            Anm_Free(M_FACE_SLOT + i);
        }
    }
}

static RESULT M_Load(void)
{
    if (!M_KeepsInterface()) {
        MUST(M_LoadInterface());
    } else {
        Anm_StartScript(&m_Gui.loading, M_LOADING_SCRIPT);
        m_Gui.loading.pending_interrupt = 1;
    }
    MUST(M_LoadStage());
    if (!M_KeepsInterface()) {
        Gui_StartHud();
    }
    Gui_LoadTextImages();
    M_StartBanners();
    return OK;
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

static void M_ShowPopup(GUI_POPUP *const popup, const int32_t value)
{
    popup->shown = true;
    Timer_Set(&popup->timer, 0);
    popup->value = value;
}

RESULT Gui_Register(void)
{
    if (!M_KeepsInterface()) {
        memset(&m_Gui, 0, sizeof(m_Gui));
        Gui_ResetDraw();
    }
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void Gui_StartMsg(const int32_t index)
{
    if (index < 0 || index >= m_Msg.count) {
        return;
    }
    m_Gui.msg = (typeof(m_Gui.msg)) {};
    m_Gui.msg.script = index;
    m_Gui.msg.pc = 0;
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        m_Gui.msg.lines[i].script_index = -1;
    }
    m_Gui.msg.skippable = true;
    if (index != 0 && index != 10) {
        return;
    }
    if (g_Session->run.stage == STAGE_6) {
        Result_Log(
            Anm_Load(EFFECT_ANM_SLOT, "data/eff06.anm", EFFECT_FIRST_SPRITE),
            LOG_LEVEL_ERROR);
    } else if (g_Session->run.stage == STAGE_EXTRA) {
        Result_Log(
            Anm_Load(EFFECT_ANM_SLOT, "data/eff07.anm", EFFECT_FIRST_SPRITE),
            LOG_LEVEL_ERROR);
        Result_Log(
            Anm_Load(
                M_STAGE_FACE_SLOT, "data/face12c.anm",
                m_StageFaceFirstSprites[0]),
            LOG_LEVEL_ERROR);
    }
}

bool Gui_IsMsgRunning(void)
{
    return m_Gui.msg.script >= 0;
}

bool Gui_MsgHoldsTimeline(void)
{
    if (m_Gui.msg.timeline_release > 0) {
        return false;
    }
    return m_Gui.msg.script >= 0;
}

bool Gui_IsMsgSkippable(void)
{
    return m_Gui.msg.skippable;
}

bool Gui_IsLoadingShown(void)
{
    return m_Gui.loading.sprite >= 0 && m_Gui.loading.stopped;
}

// Returns the width of the bar under a banner name: the name as
// Anm_MeasureText measures it at height 15, and 16 pixels more. With
// base_tsa, the name takes whole pixels, rounded down, and 4 pixels more,
// up to the texture width of its sprite. A name of whole pixels draws its
// crop of the row one texel to one pixel.
static float M_BannerWidth(const ANM_VM *const vm, const char *const name)
{
    float width;
    Result_Log(
        Anm_MeasureText(name, M_BANNER_FONT_SIZE, &width), LOG_LEVEL_WARNING);
    if (Translation_HasBaseTsa() && vm->sprite_data != nullptr) {
        width = (float)(int32_t)width + 4.0f;
        if (vm->sprite_data->texture_width < width) {
            width = vm->sprite_data->texture_width;
        }
    }
    return width + 16.0f;
}

void Gui_ShowBombName(const int32_t sprite, const char *const name)
{
    Anm_StartScript(&m_Gui.banners.bomb_portrait, M_BOMB_PORTRAIT_SCRIPT);
    Anm_SetSprite(&m_Gui.banners.bomb_portrait, sprite);
    Anm_StartScript(&m_Gui.banners.bomb_name, M_BOMB_NAME_SCRIPT);
    m_Gui.banners.bomb_text = name;
    Result_Log(
        Anm_RenderText(&m_Gui.banners.bomb_name, 0xf0f0ff, 0, "%s", name),
        LOG_LEVEL_WARNING);
    m_Gui.banners.bomb_width = M_BannerWidth(&m_Gui.banners.bomb_name, name);
    Sound_Queue(SOUND_CARD);
}

void Gui_EndBombName(void)
{
    m_Gui.banners.bomb_name.pending_interrupt = 1;
}

void Gui_ShowSpellCardName(const int32_t sprite, const char *const name)
{
    Note_Remove();
    Anm_StartScript(&m_Gui.banners.spell_portrait, M_SPELL_PORTRAIT_SCRIPT);
    Anm_SetSprite(
        &m_Gui.banners.spell_portrait, sprite + M_SPELL_PORTRAIT_SPRITE);
    Anm_StartScript(&m_Gui.banners.spell_name, M_SPELL_NAME_SCRIPT);
    m_Gui.banners.spell_text = name;
    ANM_VM *const vm = &m_Gui.banners.spell_name;
    Result_Log(
        Translation_HasBaseTsa()
            ? Anm_RenderText(vm, 0xfff0f0, 0, "%s", name)
            : Anm_RenderTextRightAligned(vm, 0xfff0f0, 0, "%s", name),
        LOG_LEVEL_WARNING);
    m_Gui.banners.spell_width = M_BannerWidth(vm, name);
    Sound_Queue(SOUND_CARD);
}

void Gui_EndSpellCardName(void)
{
    m_Gui.banners.spell_name.pending_interrupt = 1;
}

void Gui_ShowSpellCardBonus(const int32_t bonus)
{
    M_ShowPopup(&m_Gui.popups.spell_bonus, bonus);
    m_Gui.popups.spell_bonus.pos = (VEC3) { 224, 16, 0 };
}

void Gui_ShowBonusPopup(const int32_t bonus)
{
    M_ShowPopup(&m_Gui.popups.bonus, bonus);
    m_Gui.popups.bonus.pos = (VEC3) { 416, 32, 0 };
}

void Gui_ShowFullPowerPopup(void)
{
    M_ShowPopup(&m_Gui.popups.full_power, 0);
    m_Gui.popups.full_power.pos = (VEC3) { 416, 232, 0 };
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
