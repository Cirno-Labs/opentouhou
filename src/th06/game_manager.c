#include "th06/game_manager.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/bullet.h"
#include "th06/buttons.h"
#include "th06/ecl.h"
#include "th06/effect.h"
#include "th06/enemy.h"
#include "th06/gui.h"
#include "th06/player.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"

#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/random.h"

GAME_MANAGER g_GameManager;

#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 2
#define M_SPELL_CARD_COUNT 64
#define M_SPELL_CARD_BYTES 64

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static void M_InitSpellCard(SPELL_CARD_RECORD *const card, const uint16_t index)
{
    uint8_t bytes[M_SPELL_CARD_BYTES];
    for (int32_t i = 0; i < M_SPELL_CARD_BYTES; i += 2) {
        const uint16_t value = Random_U16();
        bytes[i] = (uint8_t)value;
        bytes[i + 1] = (uint8_t)(value >> 8);
    }
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    Reader_Skip(&reader, 9);
    Reader_ReadBytes(
        &reader, card->header.reserved, sizeof(card->header.reserved));
    card->bonus = Reader_ReadI32(&reader);
    Reader_Skip(&reader, 2);
    card->checksum = Reader_ReadU8(&reader);
    Reader_ReadBytes(&reader, card->history, sizeof(card->history));
    Reader_ReadBytes(&reader, card->name_bytes, sizeof(card->name_bytes));
    card->name[0] = '\0';
    card->header.magic = 0x4b544143;
    card->header.size = M_SPELL_CARD_BYTES;
    card->header.size2 = M_SPELL_CARD_BYTES;
    card->header.version = 0x10;
    card->index = index;
    card->attempts = 0;
    card->captures = 0;
}

static void M_NewGame(void)
{
    GAME_MANAGER *const gm = &g_GameManager;
    gm->play_area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
    gm->player_area = (PLAY_RECT) { 8.0f, 16.0f, 368.0f, 416.0f };
    Session_NewGame();
    for (uint16_t i = 0; i < M_SPELL_CARD_COUNT; i++) {
        M_InitSpellCard(&gm->records.spell_cards[i], i);
    }
    const int32_t shot =
        g_Session->run.character * 2 + g_Session->run.shot_type;
    uint32_t high = g_Session->score.high;
    Saves_LoadGameRecords(
        &high, gm->records.spell_cards, gm->records.clears,
        gm->records.practice, shot, g_Session->run.difficulty);
    Session_SetHighScore(high);
    if (g_Session->run.in_practice) {
        Session_SetHighScore(
            gm->records
                .practice[shot][g_Session->run.stage][g_Session->run.difficulty]
                .score);
    }
    Session_ResetRank();
}

static RESULT M_Added(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!gm->mode.next_stage) {
        M_NewGame();
    }
    Session_StartStage(gm->mode.next_stage);
    gm->mode.paused = 0;
    if (!g_Session->run.in_replay) {
        CLEAR_RECORD *const clear =
            &gm->records.clears
                 [g_Session->run.character * 2 + g_Session->run.shot_type];
        if (g_Session->stats.continues_used == 0
            && clear->without_continues[g_Session->run.difficulty]
                < g_Session->run.stage - 1) {
            clear->without_continues[g_Session->run.difficulty] =
                (uint8_t)(g_Session->run.stage - 1);
        }
        if (clear->with_continues[g_Session->run.difficulty]
            < g_Session->run.stage - 1) {
            clear->with_continues[g_Session->run.difficulty] =
                (uint8_t)(g_Session->run.stage - 1);
        }
    }
    bool replay_failed = false;
    if (g_Session->run.in_replay) {
        replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, gm->mode.replay_path),
            LOG_LEVEL_ERROR);
        Session_ResumeReplay();
    }
    Random_ResetGenerated();
    Session_SetRngSeed(g_Random->seed);
    MUST(Stage_Register(), "stage background");
    MUST(Player_Register(), "player");
    MUST(Bullet_Register(), "bullets");
    MUST(Enemy_Register(), "enemies");
    MUST(Ecl_Load(), "enemy scripts");
    MUST(Effect_Register(), "effects");
    MUST(Gui_Register(), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th6_00.rpy"));
    }
    if (!g_Session->run.in_demo && g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    gm->mode.in_continue_menu = false;
    gm->mode.playing = true;
    if (!gm->mode.next_stage) {
        Saves_ResetFrames();
    }
    gm->mode.frozen = false;
    Session_OpenStage();
    Ascii_Reset();
    if (replay_failed) {
        Scene_Request(SCENE_TITLE);
    }
    return OK;
}

static void M_Deleted(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!g_Session->run.in_demo) {
        Sound_StopMusic();
    }
    Stage_Remove();
    Bullet_Remove();
    Player_Remove();
    Enemy_Remove();
    Ecl_Free();
    Effect_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
    Replay_EndStage();
    gm->mode.playing = false;
    Ascii_Reset();
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (g_Session->run.in_demo) {
        if (Buttons_Pressed(BUTTONS_MASK_any)) {
            Scene_Request(SCENE_TITLE);
        }
        gm->mode.demo_frames++;
        if (gm->mode.demo_frames == 3600) {
            ScreenEffect_FadeOut(120, 0);
        }
        if (gm->mode.demo_frames >= 3720) {
            Scene_Request(SCENE_TITLE);
        }
    }
    if (!gm->mode.in_continue_menu && gm->mode.paused == 0
        && !g_Session->run.in_demo && g_Buttons.pressed.menu) {
        gm->mode.paused = 1;
        Scene_Push(SCENE_PAUSE);
        gm->play_area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
    }
    gm->mode.playing = !gm->mode.in_continue_menu && gm->mode.paused == 0;
    gm->camera.viewport = (VIEWPORT) {
        .x = (float)(uint32_t)gm->play_area.x,
        .y = (float)(uint32_t)gm->play_area.y,
        .width = (float)(uint32_t)gm->play_area.width,
        .height = (float)(uint32_t)gm->play_area.height,
        .min_z = 0.5f,
        .max_z = 1.0f,
    };
    GameManager_SetUpCamera(0.0f);
    if (gm->mode.paused == 1 || gm->mode.paused == 2
        || gm->mode.in_continue_menu) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    gm->stage_frames++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (gm->mode.paused != 0) {
        gm->mode.paused = 2;
    }
    return CHAIN_CONTINUE;
}

void GameManager_Reset(GAME_MANAGER *const gm)
{
    *gm = (GAME_MANAGER) {
        .play_area = { 32.0f, 16.0f, 384.0f, 448.0f },
    };
}

bool GameManager_IsExtraUnlocked(const int32_t character, const int32_t shot)
{
    const CLEAR_RECORD *const clear =
        &g_GameManager.records.clears[character * 2 + shot];
    return clear->without_continues[1] == 99
        || clear->without_continues[2] == 99
        || clear->without_continues[3] == 99;
}

bool GameManager_IsAnyExtraUnlocked(void)
{
    return GameManager_IsExtraUnlocked(0, 0)
        || GameManager_IsExtraUnlocked(0, 1)
        || GameManager_IsExtraUnlocked(1, 0)
        || GameManager_IsExtraUnlocked(1, 1);
}

bool GameManager_IsInPlayArea(
    const float x, const float y, const float width, const float height)
{
    const PLAY_RECT *const area = &g_GameManager.play_area;
    // Negated comparisons keep a NaN coordinate inside, as in the original.
    return !(x + width / 2.0f < 0.0f) && !(x - width / 2.0f > area->width)
        && !(y + height / 2.0f < 0.0f) && !(y - height / 2.0f > area->height);
}

RESULT GameManager_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Calc, &g_GameManager);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    g_GameManager.stage_frames = 0;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &g_GameManager);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void GameManager_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

void GameManager_SetUpCamera(const float extra_far)
{
    const VIEWPORT *const viewport = &g_GameManager.camera.viewport;
    const float mid_x = viewport->width / 2.0f;
    const float half_height = viewport->height / 2.0f;
    const float aspect = viewport->width / viewport->height;
    const float fov = 0.5235988f;
    const float distance = half_height / X87_Tan(fov / 2.0f);
    const VEC3 up = { 0.0f, 1.0f, 0.0f };
    const VEC3 at = { mid_x + g_GameManager.camera.offset_x,
                      -half_height + g_GameManager.camera.offset_y, 0.0f };
    const VEC3 from = { mid_x, -half_height,
                        -distance * g_GameManager.camera.zoom };
    g_GameManager.camera.view = Mat4_LookAtLH(from, at, up);
    g_GameManager.camera.distance = Math_Abs(distance);
    g_GameManager.camera.projection =
        Mat4_PerspectiveFovLH(fov, aspect, 100.0f, 10000.0f + extra_far);
}

void GameManager_SetUpFixedCamera(const float extra_far)
{
    const VIEWPORT *const viewport = &g_GameManager.camera.viewport;
    const float mid_x = viewport->width / 2.0f;
    const float half_height = viewport->height / 2.0f;
    const float aspect = viewport->width / viewport->height;
    const float fov = 0.5235988f;
    const float distance = half_height / X87_Tan(fov / 2.0f);
    const VEC3 up = { 0.0f, 1.0f, 0.0f };
    const VEC3 at = { mid_x, -half_height, 0.0f };
    const VEC3 from = { mid_x, -half_height, -distance };
    g_GameManager.camera.view = Mat4_LookAtLH(from, at, up);
    g_GameManager.camera.distance = Math_Abs(distance);
    g_GameManager.camera.projection =
        Mat4_PerspectiveFovLH(fov, aspect, 100.0f, 10000.0f + extra_far);
}

ANM_DRAW GameManager_GetScreenDrawContext(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view =
        Anm_GetScreenView(g_GameManager.camera.viewport, ANM_VIEW_PLAY_AREA);
    return draw;
}

ANM_DRAW GameManager_GetDrawContext(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = (GFX_VIEW) {
        .view = g_GameManager.camera.view,
        .projection = g_GameManager.camera.projection,
        .viewport = g_GameManager.camera.viewport,
        // The stage leaves this fog on for everything drawn after it.
        .fog = Stage_GetFog(1000.0f, 2000.0f),
        .id = ANM_VIEW_CAMERA,
    };
    return draw;
}
