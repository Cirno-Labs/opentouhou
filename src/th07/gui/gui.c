#include "th07/gui/gui.h"

#include "th07/anm.h"
#include "th07/bullet.h"
#include "th07/buttons.h"
#include "th07/enemy.h"
#include "th07/files.h"
#include "th07/game_manager.h"
#include "th07/game_time.h"
#include "th07/gui/draw.h"
#include "th07/gui/gui.h"
#include "th07/gui/text_image.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/json.h"
#include "core/vfs.h"
#include "shell/game.h"
#include "stg/chain.h"
#include "stg/note.h"
#include "stg/script_diff.h"
#include "stg/translation.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 13
#define M_FRONT_SLOT 0x15
#define M_FRONT_TEXTURE_SLOT 0x16 // the second ANM of front.anm
#define M_LOADING_SLOT 0x17
#define M_STAGE_TEXT_SLOT 0x18
#define M_FACE_SLOT 0x19
#define M_STAGE_FACE_SLOT 0x1c
#define M_SNAPSHOT_TEXTURE_SLOT 4
#define M_FRONT_SCRIPT 0x600
#define M_LOADING_SCRIPT 0x61e
#define M_SNAPSHOT_SCRIPT 0x725
#define M_TITLE_SCRIPT 0x800
#define M_SONG_TITLE_SCRIPT 0x804
#define M_STAGE_6_SONG_TITLE_SCRIPT 0x805
#define M_SONG_TITLE_SPRITE 0x803
#define M_LINE_SCRIPT 0x700
#define M_NAMEPLATE_SCRIPT 0x702
#define M_BOMB_NAME_SCRIPT 0x704
#define M_SPELL_NAME_SCRIPT 0x705
#define M_PLAYER_PORTRAIT 0x4a0
#define M_BOMB_PORTRAIT_SCRIPT 0x4a1
#define M_BOSS_PORTRAIT_SCRIPT 0x4a2
#define M_SPELL_PORTRAIT_SCRIPT 0x4a3
#define M_BOMB_GLOW_SCRIPT 0x4a4
#define M_SPELL_GLOW_SCRIPT 0x4a5
#define M_BOMB_FRAME_SCRIPT 0x4a6
#define M_SPELL_FRAME_SCRIPT 0x4a7
#define M_GLOW_SPRITE 0x4ac
#define M_BOSS_PORTRAIT_SPRITE 0x4ad
#define M_BOSS_ART_TARGET_SPRITE 0x609
#define M_STAGE_ART_SPRITE 0x60e // two a stage: the stage, then its boss
#define M_CAPTION_SPRITE 0x10c
#define M_LINE_FONT_SIZE 15
#define M_NAME_FONT_SIZE 15
#define M_SHOOT_WAIT_FRAMES 12
#define M_BONUS_POPUP_FRAMES 250
#define M_NOTICE_POPUP_FRAMES 180
#define M_SPELL_BONUS_POPUP_FRAMES 280

#define M_PATH_SIZE 32
#define M_DIFF_ARENA_CAPACITY (16 * 1024 * 1024)

// Tells how a frame of the dialogue script ended.
typedef enum {
    M_RUN_ENDED,
    M_RUN_WAITING, // the next instruction is not due yet
    M_RUN_HALTED, // an instruction holds the script and its timer
} M_RUN;

typedef struct {
    const char *face;
    const char *loading;
} M_CHARACTER_FILES;

static GUI m_Gui;
const GUI *const g_Gui = &m_Gui;

static const M_CHARACTER_FILES m_CharacterFiles[] = {
    { "data/face_rm00.anm", "data/loading.anm" },
    { "data/face_mr00.anm", "data/loading2.anm" },
    { "data/face_sk00.anm", "data/loading3.anm" },
};

static const uint32_t m_TextColors[MSG_SIDE_COUNT] = {
    COLOR_ARGB(0x00, 0xe8, 0xf0, 0xff),
    COLOR_ARGB(0x00, 0xff, 0xe8, 0xf0),
};

static const MSG_LIMITS m_MsgLimits = {
    .last_op = MSG_OP_FADE_OUT_SCREEN,
    .song_count = STAGE_SONG_COUNT,
};

static MSG_FILE m_Msg;
static CHAIN_ELEM m_CalcElem;

static bool M_KeepsInterface(void)
{
    return g_Session->run.stage_cleared;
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

// Copies the art of sprite in the second texture of front.anm to where
// sprite 0x609 shows it.
static void M_ShowArt(const int32_t sprite)
{
    Result_Log(
        Anm_CopyTextureRect(
            M_FRONT_SLOT, M_SpriteRect(M_BOSS_ART_TARGET_SPRITE),
            M_FRONT_TEXTURE_SLOT, M_SpriteRect(sprite)),
        LOG_LEVEL_WARNING);
}

// Requests the copy of the play area into the snapshot's sprite.
static void M_RequestSnapshot(void)
{
    if (!Gfx_IsStarted()) {
        return;
    }
    const ANM_SPRITE *const sprite = m_Gui.loading.snapshot.sprite_data;
    ASSERT(sprite != nullptr);
    Anm_SetPendingCopy(
        M_SNAPSHOT_TEXTURE_SLOT, (GFX_RECT) { 32, 16, 384, 448 },
        (GFX_RECT) {
            (int32_t)sprite->x0,
            (int32_t)sprite->y0,
            (int32_t)sprite->width,
            (int32_t)sprite->height,
        });
}

static void M_PlaySong(const int32_t song)
{
    Sound_PlayMusic(g_Stage->data.song_paths[song]);
}

static bool M_SkipHeld(void)
{
    return m_Gui.msg.skippable && Buttons_FromWord(g_Buttons->play_word).skip;
}

static bool M_ShootPressed(void)
{
    return Buttons_FromWord(g_Buttons->play_word).shoot
        && !Buttons_FromWord(g_Buttons->previous_play_word).shoot;
}

static void M_UpdatePopup(
    GUI_POPUP *const popup, const int32_t frames, const bool slide)
{
    if (!popup->shown) {
        return;
    }
    if (slide) {
        popup->pos.x = popup->timer.current < 30
            ? Timer_AsFloat(&popup->timer) * -312.0f / 30.0f + 416.0f
            : 104.0f;
    }
    if (popup->timer.current >= frames) {
        popup->shown = false;
    }
    Timer_TickAt(&popup->timer, GameTime_GetSpeed());
}

static void M_UpdateInterface(void)
{
    Gui_StepHud();
    Anm_StepVms(m_Gui.banners.titles, GUI_TITLE_COUNT);
    Anm_Step(&m_Gui.banners.bomb_portrait);
    Anm_Step(&m_Gui.banners.bomb_glow);
    Anm_Step(&m_Gui.banners.bomb_frame);
    Anm_Step(&m_Gui.banners.bomb_name);
    Anm_Step(&m_Gui.banners.spell_portrait);
    Anm_Step(&m_Gui.banners.spell_glow);
    Anm_Step(&m_Gui.banners.spell_frame);
    Anm_Step(&m_Gui.banners.spell_name);
    Gui_StepBars();
    if (m_Gui.loading.icon.sprite >= 0) {
        if (Anm_Step(&m_Gui.loading.icon)) {
            m_Gui.loading.icon.sprite = -1;
        }
        if (Anm_Step(&m_Gui.loading.snapshot)) {
            m_Gui.loading.snapshot.sprite = -1;
        }
    }
    Gui_StepTiles();
    M_UpdatePopup(&m_Gui.popups.bonus, M_BONUS_POPUP_FRAMES, true);
    M_UpdatePopup(&m_Gui.popups.notice, M_NOTICE_POPUP_FRAMES, true);
    M_UpdatePopup(&m_Gui.popups.spell_bonus, M_SPELL_BONUS_POPUP_FRAMES, false);
}

// Writes the replay being played to path again if its score changed.
static void M_ResaveReplay(const char *const path)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    const bool saved =
        Result_Log(Replay_ResaveIfScoreChanged(&writer), LOG_LEVEL_WARNING);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    if (saved && size != 0) {
        Saves_PutReplayFile(path, data, size);
    } else if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

static void M_NextScene(void)
{
    const GAME_MANAGER *const gm = g_GameManager;
    Session_ShowScore();
    if (g_Session->run.in_practice) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else if (g_Session->run.stage < STAGE_6) {
        if (g_Session->run.in_replay
            && !Replay_HasStage(g_Session->run.stage + 1)) {
            Scene_Notify(SCENE_EVENT_REPLAY_END);
            return;
        }
        Anm_InitVm(&m_Gui.loading.caption);
        Anm_SetSprite(&m_Gui.loading.caption, M_CAPTION_SPRITE);
        m_Gui.next_stage_requested = true;
        m_Gui.msg.script = GUI_MSG_TO_NEXT_STAGE;
    } else if (!g_Session->run.in_replay) {
        if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
            Progress_MarkCleared(
                g_Session->run.shot_index, DIFFICULTY_EXTRA, false);
        }
        if (g_Session->run.difficulty >= DIFFICULTY_EXTRA) {
            Progress_CountClear();
        }
        Session_MarkCleared();
        Scene_Notify(
            g_Session->run.difficulty >= DIFFICULTY_EXTRA
                ? SCENE_EVENT_ENTER_SCORE
                : SCENE_EVENT_GAME_CLEAR);
    } else {
        // Only a Phantasm replay is saved again, as in the original.
        if (g_Session->run.stage == STAGE_PHANTASM) {
            M_ResaveReplay(gm->mode.replay_path);
        }
        Scene_Notify(SCENE_EVENT_REPLAY_END);
    }
}

// Starts the portrait script or sprite of instr. Retail reads the width of
// the new sprite at once, so a script or sprite without one crashes it.
static void M_ShowPortrait(const MSG_INSTR *const instr)
{
    ANM_VM *const portrait = &m_Gui.msg.portraits[instr->who];
    const bool boss = instr->who != 0;
    if (instr->opcode == MSG_OP_PORTRAIT_SCRIPT) {
        Anm_StartScript(
            portrait,
            instr->index + (boss ? M_BOSS_PORTRAIT_SCRIPT : M_PLAYER_PORTRAIT));
        ASSERT(portrait->sprite_data != nullptr);
        portrait->pos_offset.x =
            portrait->sprite_data->width > 128.0f ? -112.0f : 0.0f;
        return;
    }
    Anm_SetSprite(
        portrait,
        instr->index + (boss ? M_BOSS_PORTRAIT_SPRITE : M_PLAYER_PORTRAIT));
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

static void M_ShowLine(const MSG_INSTR *const instr)
{
    if (instr->index == 0 && m_Gui.msg.lines[1].script_index >= 0) {
        Result_Log(
            Anm_RenderText(
                &m_Gui.msg.lines[1], m_TextColors[instr->who], 0, "%s", " "),
            LOG_LEVEL_WARNING);
    }
    ANM_VM *const line = &m_Gui.msg.lines[instr->index];
    Anm_StartScript(line, instr->index + M_LINE_SCRIPT);
    line->font_height = M_LINE_FONT_SIZE;
    line->font_width = line->font_height;
    if (instr->removes_note) {
        Note_Remove();
    }
    Result_Log(
        Anm_RenderText(line, m_TextColors[instr->who], 0, "%s", instr->text),
        LOG_LEVEL_WARNING);
    m_Gui.msg.wait_frames = 0;
}

// Returns whether the wait of instr holds the script this frame. The
// shoot button ends it only after 12 frames, and only on the frame it is
// pressed.
static bool M_Waits(const MSG_INSTR *const instr)
{
    if (M_SkipHeld()
        || (M_ShootPressed() && m_Gui.msg.wait_frames >= M_SHOOT_WAIT_FRAMES)) {
        return false;
    }
    if (m_Gui.msg.wait_frames >= instr->value) {
        return false;
    }
    m_Gui.msg.wait_frames++;
    return true;
}

static void M_ShowSongTitle(const int32_t song)
{
    ANM_VM *const title = &m_Gui.banners.titles[0];
    Anm_StartScript(
        title,
        g_Session->run.stage != STAGE_6 //
            ? M_SONG_TITLE_SCRIPT
            : M_STAGE_6_SONG_TITLE_SCRIPT);
    Anm_SetSprite(title, song + M_SONG_TITLE_SPRITE);
    M_PlaySong(song);
}

static void M_ClearStage(void)
{
    Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
    if (g_Session->run.stage < STAGE_6) {
        Anm_StartScript(&m_Gui.loading.icon, M_LOADING_SCRIPT);
        Anm_StartScript(&m_Gui.loading.snapshot, M_SNAPSHOT_SCRIPT);
        M_RequestSnapshot();
    } else {
        Session_EndExtends();
    }
}

static M_RUN M_RunInstrs(void)
{
    const MSG_SCRIPT *const script = &m_Msg.scripts[m_Gui.msg.script];
    while (true) {
        const MSG_INSTR *const instr = &script->instrs[m_Gui.msg.pc];
        if (m_Gui.msg.timer.current < instr->time) {
            return M_RUN_WAITING;
        }
        switch (instr->opcode) {
        case MSG_OP_END:
            m_Gui.msg.script = GUI_MSG_NONE;
            return M_RUN_ENDED;
        case MSG_OP_PORTRAIT_SCRIPT:
        case MSG_OP_PORTRAIT_SPRITE:
            M_ShowPortrait(instr);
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
            M_ShowSongTitle(instr->value);
            break;
        case MSG_OP_NAMEPLATE: {
            ANM_VM *const nameplate = &m_Gui.msg.nameplates[instr->index];
            Anm_StartScript(nameplate, instr->index + M_NAMEPLATE_SCRIPT);
            if (instr->removes_note) {
                Note_Remove();
            }
            if (!Gui_TextImageReplaces(M_NAMEPLATE_SCRIPT)) {
                Result_Log(
                    Translation_HasBaseTsa()
                        ? Anm_RenderText(
                              nameplate, m_TextColors[instr->who], 0, "%s",
                              instr->text)
                        : Anm_RenderTextRightAligned(
                              nameplate, m_TextColors[instr->who], 0, "%s",
                              instr->text),
                    LOG_LEVEL_WARNING);
            }
            m_Gui.msg.wait_frames = 0;
            break;
        }
        case MSG_OP_STAGE_CLEAR:
            M_ClearStage();
            break;
        case MSG_OP_HALT:
            return M_RUN_HALTED;
        case MSG_OP_NEXT_SCENE:
            M_NextScene();
            return M_RUN_HALTED;
        case MSG_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(4.0f);
            break;
        case MSG_OP_SKIPPABLE:
            m_Gui.msg.skippable = instr->value != 0;
            break;
        case MSG_OP_FADE_OUT_SCREEN:
            ScreenEffect_FadeOutScreen(
                0x192, COLOR_ARGB(0x00, 0xff, 0xff, 0xff));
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
    if (M_SkipHeld()) {
        Timer_Set(
            &m_Gui.msg.timer,
            m_Msg.scripts[m_Gui.msg.script].instrs[m_Gui.msg.pc].time);
    }
    // Ends a pending Border too, which then awards its bonus.
    if (g_Player.border_state != PLAYER_BORDER_NONE) {
        Player_EndBorder();
    }
    if (g_Player.state.value != PLAYER_DYING) {
        Item_CollectAll();
    }
    switch (M_RunInstrs()) {
    case M_RUN_ENDED:
        return;
    case M_RUN_WAITING:
        Timer_TickAt(&m_Gui.msg.timer, GameTime_GetSpeed());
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
    if (m_Gui.msg.timer.current < GUI_BOX_OPEN_FRAMES && M_SkipHeld()) {
        Timer_Set(&m_Gui.msg.timer, GUI_BOX_OPEN_FRAMES);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Gui.next_stage_requested) {
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
        m_Gui.next_stage_requested = false;
    }
    M_UpdateInterface();
    M_RunMsg();
    m_Gui.frames++;
    if (g_Session->run.stage == STAGE_6 && m_Gui.frames == 300) {
        M_PlaySong(0);
    }
    return CHAIN_CONTINUE;
}

static void M_HideInterface(void)
{
    m_Gui.loading.icon.sprite = -1;
    m_Gui.loading.caption.sprite = -1;
    m_Gui.loading.snapshot.sprite = -1;
    Gui_StopTiles();
}

static RESULT M_LoadInterface(void)
{
    MUST(Anm_Load(M_FRONT_SLOT, "data/front.anm", M_FRONT_SCRIPT));
    M_HideInterface();
    const uint8_t character = g_Session->run.character;
    if (character < ARRAY_SIZE(m_CharacterFiles)) {
        const M_CHARACTER_FILES *const files = &m_CharacterFiles[character];
        MUST(Anm_Load(M_FACE_SLOT, files->face, M_PLAYER_PORTRAIT));
        MUST(Anm_Load(M_LOADING_SLOT, files->loading, M_LOADING_SCRIPT));
    }
    return OK;
}

// Starts the transition from the last stage: the snapshot of its play
// area breaks up into tiles.
static void M_StartTransition(void)
{
    M_HideInterface();
    Anm_StartScript(&m_Gui.loading.snapshot, M_SNAPSHOT_SCRIPT);
    m_Gui.loading.snapshot.pending_interrupt = 1;
    M_RequestSnapshot();
    Gui_StartTiles();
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
    Msg_Free(&m_Msg);
    READER reader;
    MUST(Vfs_Open(Shell_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = Msg_Read(&reader, &m_MsgLimits, &m_Msg);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    M_PatchMsg(path);
    m_Gui.msg.script = GUI_MSG_NONE;
    m_Gui.msg.pc = 0;
    return OK;
}

static RESULT M_LoadStage(void)
{
    const int32_t stage = g_Session->run.stage;
    FAIL_IF(
        stage < STAGE_1 || stage > STAGE_PHANTASM, "stage %d has no interface",
        stage);
    M_ShowArt(M_STAGE_ART_SPRITE + 2 * (stage - 1));
    char path[M_PATH_SIZE];
    snprintf(path, sizeof(path), "data/face_%02d_00.anm", stage);
    MUST(Anm_Load(M_STAGE_FACE_SLOT, path, M_BOSS_PORTRAIT_SPRITE));
    snprintf(path, sizeof(path), "data/std%dtxt.anm", stage);
    MUST(Anm_Load(M_STAGE_TEXT_SLOT, path, M_TITLE_SCRIPT));
    snprintf(path, sizeof(path), "data/msg%d.dat", stage);
    return M_LoadMsg(path);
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
    GUI *const gui = &m_Gui;
    Anm_StartScript(&gui->banners.bomb_portrait, M_BOMB_PORTRAIT_SCRIPT);
    Anm_StartScript(&gui->banners.spell_portrait, M_SPELL_PORTRAIT_SCRIPT);
    Anm_StartScript(&gui->banners.bomb_name, M_BOMB_NAME_SCRIPT);
    Anm_StartScript(&gui->banners.spell_name, M_SPELL_NAME_SCRIPT);
    Anm_StartVmSeries(gui->banners.titles, M_TITLE_SCRIPT, GUI_TITLE_COUNT);
    Gui_StartStageBars();
    M_StopBanner(&gui->banners.bomb_portrait);
    M_StopBanner(&gui->banners.bomb_glow);
    M_StopBanner(&gui->banners.bomb_frame);
    M_StopBanner(&gui->banners.bomb_name);
    M_StopBanner(&gui->banners.spell_portrait);
    M_StopBanner(&gui->banners.spell_glow);
    M_StopBanner(&gui->banners.spell_frame);
    M_StopBanner(&gui->banners.spell_name);
    gui->banners.bomb_name.font_width = M_NAME_FONT_SIZE;
    gui->banners.bomb_name.font_height = M_NAME_FONT_SIZE;
    gui->banners.spell_name.font_width = M_NAME_FONT_SIZE;
    gui->banners.spell_name.font_height = M_NAME_FONT_SIZE;
    gui->msg.script = GUI_MSG_NONE;
    gui->popups.bonus.shown = false;
    gui->popups.notice.shown = false;
    gui->popups.spell_bonus.shown = false;
}

static void M_Release(void)
{
    Anm_Free(M_STAGE_TEXT_SLOT);
    for (int32_t slot = M_STAGE_FACE_SLOT; slot <= 0x1f; slot++) {
        Anm_Free(slot);
    }
    Msg_Free(&m_Msg);
    Gui_FreeTextImages();
    if (!M_KeepsInterface()) {
        Anm_Free(M_FRONT_SLOT);
        Anm_Free(M_LOADING_SLOT);
        Anm_Free(M_FACE_SLOT);
        Anm_Free(0x1a);
        Anm_Free(0x1b);
        Anm_Free(M_FRONT_TEXTURE_SLOT);
        // The original frees the dialogue state, so no dialogue runs.
        m_Gui.msg.script = GUI_MSG_NONE;
    }
}

static RESULT M_Load(void)
{
    m_Gui.frames = 0;
    if (!M_KeepsInterface()) {
        MUST(M_LoadInterface());
    } else {
        M_StartTransition();
    }
    MUST(M_LoadStage());
    if (!M_KeepsInterface()) {
        Gui_StartHud();
    }
    M_StartBanners();
    Gui_LoadTextImages();
    Gui_ShowStageImages(g_Session->run.stage);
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

static void M_ShowPopup(
    GUI_POPUP *const popup, const VEC3 pos, const int32_t value)
{
    popup->pos = pos;
    popup->shown = true;
    Timer_Set(&popup->timer, 0);
    popup->value = value;
}

static void M_ShowNotice(const GUI_NOTICE kind, const int32_t value)
{
    M_ShowPopup(&m_Gui.popups.notice, (VEC3) { 416.0f, 168.0f, 0.0f }, value);
    m_Gui.popups.notice_kind = kind;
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
    ASSERT(index >= 0);
    if (index >= m_Msg.count) {
        return;
    }
    memset(&m_Gui.msg, 0, sizeof(m_Gui.msg));
    m_Gui.msg.script = index;
    m_Gui.msg.pc = 0;
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        m_Gui.msg.lines[i].script_index = -1;
    }
    m_Gui.msg.skippable = true;
    const BULLET_DROPS drops = Bullet_ClearAllToItems();
    Item_SpawnDrops(drops.drops, drops.count);
    Enemy_ClearForBonus(0, 0);
    Item_CollectAll();
    if (index % 10 != 0) {
        return;
    }
    const int32_t stage = g_Session->run.stage;
    if (stage >= STAGE_1 && stage <= STAGE_PHANTASM) {
        M_ShowArt(M_STAGE_ART_SPRITE + 2 * (stage - 1) + 1);
    }
    switch (stage) {
    case STAGE_6:
    case STAGE_PHANTASM:
        Stage_UseSpellBackgrounds(2, g_Stage->spell_background.count);
        Bullet_ClearToBossStars();
        break;
    case STAGE_EXTRA:
        Stage_UseSpellBackgrounds(1, 2);
        Bullet_ClearToBossStars();
        break;
    default:
        break;
    }
}

bool Gui_IsMsgRunning(void)
{
    return m_Gui.msg.script >= 0 || m_Gui.msg.script == GUI_MSG_TO_NEXT_STAGE;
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
    return m_Gui.loading.icon.sprite >= 0 && m_Gui.loading.icon.stopped;
}

void Gui_ShowBombName(const int32_t sprite, const char *const name)
{
    GUI *const gui = &m_Gui;
    Anm_StartScript(&gui->banners.bomb_portrait, M_BOMB_PORTRAIT_SCRIPT);
    Anm_SetSprite(&gui->banners.bomb_portrait, sprite);
    Anm_StartScript(&gui->banners.bomb_glow, M_BOMB_GLOW_SCRIPT);
    Anm_SetSprite(&gui->banners.bomb_glow, M_GLOW_SPRITE);
    Anm_StartScript(&gui->banners.bomb_frame, M_BOMB_FRAME_SCRIPT);
    Anm_SetSprite(&gui->banners.bomb_frame, M_GLOW_SPRITE);
    Anm_StartScript(&gui->banners.bomb_name, M_BOMB_NAME_SCRIPT);
    Result_Log(
        Anm_RenderText(
            &gui->banners.bomb_name, COLOR_ARGB(0x00, 0xf0, 0xf0, 0xff), 0,
            "%s", name),
        LOG_LEVEL_WARNING);
    Gui_ShowBombBar();
    Sound_Queue(SOUND_CARD);
}

void Gui_EndBombName(void)
{
    m_Gui.banners.bomb_name.pending_interrupt = 1;
    Gui_EndBombBar();
}

void Gui_ShowSpellCardName(const int32_t sprite, const char *const name)
{
    Note_Remove();
    GUI *const gui = &m_Gui;
    if (sprite >= 0) {
        ANM_VM *const portrait = &gui->banners.spell_portrait;
        Anm_StartScript(portrait, M_SPELL_PORTRAIT_SCRIPT);
        Anm_SetSprite(portrait, sprite + M_BOSS_PORTRAIT_SPRITE);
        // Retail reads the width at once and crashes without a sprite.
        ASSERT(portrait->sprite_data != nullptr);
        if (portrait->sprite_data->width > 256.0f) {
            portrait->pos_offset.x = -288.0f;
        } else if (portrait->sprite_data->width > 128.0f) {
            portrait->pos_offset.x = -112.0f;
        } else {
            portrait->pos_offset.x = 0.0f;
        }
    }
    Anm_StartScript(&gui->banners.spell_glow, M_SPELL_GLOW_SCRIPT);
    Anm_SetSprite(&gui->banners.spell_glow, M_GLOW_SPRITE);
    Anm_StartScript(&gui->banners.spell_frame, M_SPELL_FRAME_SCRIPT);
    Anm_SetSprite(&gui->banners.spell_frame, M_GLOW_SPRITE);
    Anm_StartScript(&gui->banners.spell_name, M_SPELL_NAME_SCRIPT);
    Result_Log(
        Anm_RenderTextRightAligned(
            &gui->banners.spell_name, COLOR_ARGB(0x00, 0xff, 0xf0, 0xf0), 0,
            "%s", name),
        LOG_LEVEL_WARNING);
    Gui_ShowSpellBars();
    Sound_Queue(SOUND_CARD);
}

void Gui_EndSpellCardName(void)
{
    m_Gui.banners.spell_name.pending_interrupt = 1;
    Gui_EndSpellBars();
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
    M_ShowNotice(GUI_NOTICE_FULL_POWER, 0);
}

void Gui_ShowCherryFullPopup(const int32_t cherry)
{
    M_ShowNotice(GUI_NOTICE_CHERRY_MAX, cherry);
}

void Gui_ShowBorderStartPopup(void)
{
    M_ShowNotice(GUI_NOTICE_BORDER_START, 0);
}

void Gui_ShowBorderBonusPopup(const int32_t points)
{
    M_ShowNotice(GUI_NOTICE_BORDER_BONUS, points);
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
