#include "th06/game_manager.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/bullet.h"
#include "th06/buttons.h"
#include "th06/ecl.h"
#include "th06/effect.h"
#include "th06/enemy.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/player.h"
#include "th06/playfield.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"

#include "core/io/reader.h"
#include "stg/random.h"

#include <string.h>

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
    Playfield_ResetArea();
    Session_StartGame();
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
    if (!g_Session->run.stage_cleared) {
        M_NewGame();
    }
    Session_StartStage();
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
    if (!g_Session->run.stage_cleared) {
        Saves_ResetFrames();
    }
    GameTime_Freeze(false);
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
        Playfield_ResetArea();
    }
    gm->mode.playing = !gm->mode.in_continue_menu && gm->mode.paused == 0;
    Playfield_Update();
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
    memset(gm, 0, sizeof(*gm));
    GameTime_Freeze(false);
    Playfield_Reset();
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
