#include "th09/gui/state.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/bullet_pool.h"
#include "th09/effect_pool.h"
#include "th09/enemy.h"
#include "th09/ex_attack.h"
#include "th09/game_time.h"
#include "th09/gui/msg.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/spell_card.h"
#include "th09/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 0x16
#define M_SIDE_CALC_PRIORITY 0x17
#define M_STORY_FACE_SPRITE 0x680
#define M_LAST_ROUND 8 // the story's round of the last opponent
#define M_STORY_FACE_CHARACTER CHARACTER_LYRICA
#define M_REPLAY_ROUND_SCRIPT 201 // the dialogue of every later round
#define M_DIGIT 8 // front.anm's sprite of 0
#define M_SMALL_DIGIT 0x35
#define M_SONG_SCRIPT 0x57
#define M_SONG_SPRITE 0x52
#define M_OUTLINE_COLOR COLOR_ARGB(0x80, 0xff, 0xff, 0xff)
#define M_DEATH_OUTLINE_COLOR COLOR_ARGB(0x80, 0xff, 0x00, 0x00)
#define M_DEATH_OUTLINE_FRAMES 60
#define M_HIDDEN_X -999.0f

static GUI m_Gui;
static GUI_SIDE m_Sides[SIDE_SHARED];

const GUI *const g_Gui = &m_Gui;
const GUI_SIDE *const g_GuiSides = m_Sides;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_SideElems[SIDE_SHARED];
// The gui index of the song that plays, which the update shows.
static int32_t m_PlayingSong;
static bool m_StoryFaces;

static const char *const m_StoryFacePaths[2] = {
    "pl06_fc_s.anm",
    "pl06b_fc_s.anm",
};

static void M_Start(ANM_VM *const vm, const int32_t script)
{
    Anm_StartScriptAtOrigin(vm, GUI_FRONT_SPRITE + script);
}

static void M_SetSprite(ANM_VM *const vm, const int32_t sprite)
{
    Anm_SetSprite(vm, GUI_FRONT_SPRITE + sprite);
}

static bool M_InStory(void)
{
    return g_Session->run.mode != SESSION_MODE_MATCH;
}

// Starts the round's dialogue and clears its end.
static void M_ResetRound(void)
{
    const int32_t played = g_Session->match.rounds_played;
    const int32_t intro = g_Session->story.opponent->intro_script;
    Gui_StartMsg(SIDE_P1, played == 0 ? intro : M_REPLAY_ROUND_SCRIPT);
    m_Gui.round.state = GUI_ROUND_PLAYING;
    m_Gui.round.frames = 0;
    m_Gui.round.winner = SIDE_P1;
    m_Gui.round.decided = false;
}

static RESULT M_Load(void)
{
    if (Anm_GetScript(GUI_FRONT_SPRITE) == nullptr) {
        MUST(Anm_Load(ANM_SLOT_FRONT, "front.anm", GUI_FRONT_SPRITE));
    }
    const int32_t variant = g_Session->run.variants[SIDE_P1];
    m_StoryFaces = M_InStory() && g_Session->story.round == M_LAST_ROUND
        && g_Session->run.characters[SIDE_P1] == M_STORY_FACE_CHARACTER;
    if (m_StoryFaces) {
        MUST(Anm_Load(
            ANM_SLOT_STORY_FACE, m_StoryFacePaths[variant != 0 ? 1 : 0],
            M_STORY_FACE_SPRITE));
    }
    for (int32_t i = 0; i < GUI_FRAME_SPRITE_COUNT; i++) {
        M_Start(&m_Gui.frame[i], i);
    }
    for (int32_t i = 0; i < 2; i++) {
        Anm_StartScriptAtOrigin(&m_Gui.enemy_markers[i], 0);
        Anm_SetAlpha(&m_Gui.enemy_markers[i], 0);
        m_Gui.outlines[i].shown = M_OUTLINE_COLOR;
    }
    if (M_InStory()) {
        M_Start(&m_Gui.story_labels[0], 0x55);
        M_Start(&m_Gui.story_labels[1], 0x56);
        M_SetSprite(&m_Gui.story_labels[1], g_Session->story.round + 0x49);
    }
    MUST(Gui_LoadMsg());
    M_ResetRound();
    return OK;
}

static void M_Release(void)
{
    Gui_FreeMsg();
    Anm_Free(ANM_SLOT_FRONT);
    if (m_StoryFaces) {
        Anm_Free(ANM_SLOT_STORY_FACE);
        m_StoryFaces = false;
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

RESULT Gui_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    memset(&m_Gui, 0, sizeof(m_Gui));
    m_Gui.song = -1;
    m_PlayingSong = -1;
    Chain_InitElem(&m_CalcElem, calc, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

static void M_UpdateOutlines(void)
{
    for (int32_t i = 0; i < 2; i++) {
        if (m_Gui.outlines[i].frames <= 0) {
            m_Gui.outlines[i].shown = M_OUTLINE_COLOR;
            continue;
        }
        const bool odd = (m_Gui.outlines[i].frames & 1) != 0;
        m_Gui.outlines[i].shown = odd ? m_Gui.outlines[i].color : COLOR_WHITE;
        m_Gui.outlines[i].frames--;
    }
}

static void M_StartWipe(const SIDE_ID side)
{
    m_Sides[side].wipe = GUI_WIPE_IN;
    Timer_Set(&m_Sides[side].wipe_timer, 0);
}

static void M_ResetSide(const SIDE_ID side)
{
    GUI_SIDE *const gui = &m_Sides[side];
    Timer_Set(&gui->blink, 0);
    if (gui->wipe != GUI_WIPE_NONE) {
        gui->wipe = GUI_WIPE_OUT;
        Timer_Set(&gui->wipe_timer, 30);
    }
}

// Starts the next round, in the order of the original's round reset.
void Gui_ResetRound(void)
{
    Session_ResetRound();
    // The popup slots start over at 0 for both sides.
    Ascii_Reset();
    M_ResetRound();
    ExAttack_Reset();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Stage_Reset(side);
        Player_Reset(side);
        BulletPool_Reset(side);
        EffectPool_Reset(side);
        EnemyPool_Reset(side);
        M_ResetSide(side);
    }
    EffectPool_Reset(SIDE_SHARED);
}

static void M_DecideRound(void)
{
    const SIDE_ID winner = m_Gui.round.winner;
    const SIDE_ID loser = (SIDE_ID)(1 - winner);
    SpellCard_Hold(loser);
    const VEC3 center = { 0.0f, 224.0f, 0.0f };
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Player_AddAreaCircle(
            side, PLAYER_AREA_CLEAR, center, 500.0f, 0.0f, 0, 30000, 0);
        Player_AddAreaCircle(
            side, PLAYER_AREA_SPELL, center, 500.0f, 0.0f, 200, 30000, 0);
    }
    Player_EndCombo(SIDE_P1);
    Player_EndCombo(SIDE_P2);
}

static void M_ShowRoundLoss(void)
{
    const SIDE_ID winner = m_Gui.round.winner;
    const SIDE_ID loser = (SIDE_ID)(1 - winner);
    Sound_PlayEffect(SOUND_EFFECT_PLAYER_DEAD);
    Stage_Flash(loser, STAGE_FLASH_RED, 30);
    ScreenEffect_Shake(loser, 60, 16, 0);
    ScreenEffect_Shake(winner, 60, 4, 0);
}

static void M_StartRoundDialogue(void)
{
    const SIDE_ID winner = m_Gui.round.winner;
    if (!M_InStory()) {
        const int32_t needed = g_Session->match.wins_needed;
        if (g_Session->match.wins[SIDE_P1] < needed
            && g_Session->match.wins[SIDE_P2] < needed) {
            m_Gui.round.next_round = true;
        } else {
            Gui_StartRandomMsg(winner);
        }
        return;
    }
    const SESSION_OPPONENT *const opponent = g_Session->story.opponent;
    if (winner != SIDE_P1 && g_Session->sides[SIDE_P1].lives > 0.0f) {
        Session_LoseLife();
        m_Gui.round.next_round = true;
    } else if (winner == SIDE_P1) {
        Gui_StartMsg(SIDE_P1, opponent->win_script);
    } else {
        Gui_StartMsg(SIDE_P1, opponent->lose_script);
    }
}

// Returns where the match goes once the dialogue after it ends.
static GUI_NEXT M_EndMatch(void)
{
    if (!M_InStory()) {
        return GUI_NEXT_MATCH_OVER;
    }
    if (m_Gui.round.winner != SIDE_P1) {
        return GUI_NEXT_CONTINUE;
    }
    if (g_Session->story.round < M_LAST_ROUND) {
        return GUI_NEXT_STAGE;
    }
    return g_Session->run.in_replay ? GUI_NEXT_REPLAY_END : GUI_NEXT_ENDING;
}

static GUI_NEXT M_UpdateRound(void)
{
    if (m_Gui.round.state == GUI_ROUND_PLAYING) {
        return GUI_NEXT_NONE;
    }
    Anm_StepVms(m_Gui.round.sprites, 3);
    GUI_NEXT next = GUI_NEXT_NONE;
    const int32_t frames = m_Gui.round.frames;
    if (m_Gui.round.state == GUI_ROUND_SCORED) {
        Anm_StepVms(&m_Gui.round.sprites[3], 4);
        if (!Gui_IsMsgRunning()) {
            next = M_EndMatch();
        }
    } else if (frames == 0) {
        M_DecideRound();
    } else if (frames == 30) {
        M_ShowRoundLoss();
    } else if (frames == 60) {
        M_StartRoundDialogue();
    } else if (m_Gui.round.next_round && frames == 160) {
        M_StartWipe(SIDE_P1);
        M_StartWipe(SIDE_P2);
    } else if (m_Gui.round.next_round && frames == 190) {
        Gui_ResetRound();
        Session_SetStoryCpuLevel();
    }
    m_Gui.round.frames++;
    return next;
}

GUI_NEXT Gui_Update(void)
{
    Anm_StepVms(m_Gui.frame, GUI_FRAME_SPRITE_COUNT);
    Anm_StepVms(m_Gui.story_labels, 2);
    Anm_Step(&m_Gui.song_title);
    if (m_PlayingSong != m_Gui.song) {
        m_Gui.song = m_PlayingSong;
        if (m_PlayingSong >= 0) {
            M_Start(&m_Gui.song_title, M_SONG_SCRIPT);
            M_SetSprite(&m_Gui.song_title, m_PlayingSong + M_SONG_SPRITE);
        }
    }
    M_UpdateOutlines();
    const GUI_NEXT msg_next = Gui_RunMsg();
    const GUI_NEXT round_next = M_UpdateRound();
    return msg_next != GUI_NEXT_NONE ? msg_next : round_next;
}

void Gui_CountRoundWin(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    m_Gui.round.decided = true;
    if (Session_AddRoundWin(side)) {
        ANM_VM *const sprites = m_Gui.round.sprites;
        M_Start(&sprites[0], 0x3c);
        M_Start(&sprites[1], 0x3d);
        M_Start(&sprites[2], 0x3e);
        for (int32_t i = 1; i <= 2; i++) {
            sprites[i].pos_offset.x = M_HIDDEN_X;
            sprites[i].pos.x = M_HIDDEN_X;
        }
        M_SetSprite(&sprites[1 + side], 0x2c);
        M_SetSprite(&sprites[2 - side], 0x2d);
    }
    m_Gui.round.winner = side;
    m_Gui.round.state = GUI_ROUND_DECIDED;
    m_Gui.round.frames = 0;
    m_Gui.round.next_round = false;
}

// Returns value times points, or 9999990 once value passes cap.
static int32_t M_Bonus(
    const int32_t value, const int32_t cap, const int32_t points)
{
    return value > cap ? 9999990 : value * points;
}

void Gui_ScoreRoundBonus(void)
{
    M_Start(&m_Gui.round.sprites[3], 0x3f);
    M_Start(&m_Gui.round.sprites[6], 0x42);
    const SIDE_ID side = m_Gui.round.winner;
    const PLAYER *const player = &g_Players[side];
    m_Gui.round.frames = 0;
    m_Gui.round.state = GUI_ROUND_SCORED;
    m_Gui.round.bonus.lives = player->state.lives * 100000;
    m_Gui.round.bonus.max_combo = M_Bonus(player->combo.max_count, 999, 10000);
    const SPELL_CARD *const card = &g_SpellCards[side];
    m_Gui.round.bonus.level_1_attacks = M_Bonus(card->sent.attacks, 66, 150000);
    m_Gui.round.bonus.level_2_attacks = M_Bonus(card->sent.bosses, 33, 300000);
    m_Gui.round.bonus.level_3_attacks =
        M_Bonus(card->sent.counters, 33, 300000);
    m_Gui.round.bonus.story_lives = 0;
    const bool last_round =
        M_InStory() && g_Session->story.round == M_LAST_ROUND;
    if (last_round) {
        const float lives = g_Session->sides[side].lives;
        m_Gui.round.bonus.story_lives =
            lives >= 10.0f ? 99999990 : (int32_t)lives * 10000000;
    }
    m_Gui.round.bonus.total = m_Gui.round.bonus.lives
        + m_Gui.round.bonus.max_combo + m_Gui.round.bonus.level_1_attacks
        + m_Gui.round.bonus.level_2_attacks + m_Gui.round.bonus.level_3_attacks
        + m_Gui.round.bonus.story_lives;
    if (M_InStory() && side == SIDE_P1) {
        // progress: open the play record of P2's character.
        if (last_round) {
            M_Start(&m_Gui.round.sprites[4], 0x40);
            Session_StopExtends();
        }
        // The story played with extra lives scores no bonus.
        if (g_Settings->lives > 0
            && g_Session->run.mode == SESSION_MODE_STORY) {
            M_Start(&m_Gui.round.sprites[5], 0x41);
            m_Gui.round.bonus.total = 0;
        }
    }
    Session_AddScore(side, m_Gui.round.bonus.total);
}

void Gui_FlashOutline(const SIDE_ID side)
{
    m_Gui.outlines[side].frames = M_DEATH_OUTLINE_FRAMES;
    m_Gui.outlines[side].color = M_DEATH_OUTLINE_COLOR;
}

void Gui_ShowSong(const int32_t song)
{
    m_PlayingSong = song;
}

void Gui_ShowEnemyMarker(const SIDE_ID side, const VEC3 pos)
{
    Playfield_SetCamera(side);
    ANM_VM *const marker = &m_Gui.enemy_markers[side];
    if (pos.x < -112.0f || pos.x > 112.0f) {
        Anm_SetAlpha(marker, 0);
        return;
    }
    const float distance = fabsf(g_Players[side].pos.x - pos.x);
    Anm_SetAlpha(
        marker,
        distance < 64.0f ? (uint8_t)((int32_t)distance * 3 + 0x40) : 0xff);
    marker->pos = (VEC3) { Playfield_ToScreen(side, pos).x, 472.0f, 0.0f };
}

// Shows value's digits from the highest on count sprites, from sprite
// digit.
static void M_ShowDigits(
    ANM_VM *const vms, const int32_t count, int32_t value, const int32_t digit)
{
    int32_t divisor = 1;
    for (int32_t i = 1; i < count; i++) {
        divisor *= 10;
    }
    for (int32_t i = 0; i < count; i++) {
        M_SetSprite(&vms[i], value / divisor + digit);
        value %= divisor;
        divisor /= 10;
    }
}

static void M_ShowCombo(GUI_SIDE *const gui, const PLAYER *const player)
{
    const int32_t count = MIN(player->combo.count, 999);
    gui->combo[2].visible = count >= 100;
    if (count >= 100) {
        M_SetSprite(&gui->combo[2], count / 100 + M_DIGIT);
    }
    gui->combo[3].visible = count >= 10;
    if (count >= 10) {
        M_SetSprite(&gui->combo[3], count / 10 % 10 + M_DIGIT);
    }
    M_SetSprite(&gui->combo[4], count % 10 + M_DIGIT);
    const int32_t frames = player->combo.timer.current;
    uint32_t rgb = 0xd08080;
    if (frames > 0 && frames < 20) {
        rgb = (frames & 1) != 0 ? 0xff0000 : 0xffffff;
    }
    for (int32_t i = 1; i < 5; i++) {
        gui->combo[i].color = (gui->combo[i].color & 0xff000000) | rgb;
    }
    M_ShowDigits(&gui->combo[5], 6, player->combo.bonus, M_DIGIT);
}

static void M_ShowScore(GUI_SIDE *const gui, const SESSION_STATS *const stats)
{
    int32_t score = (int32_t)stats->score.shown;
    gui->score[0].visible = score >= 100000000;
    if (score >= 100000000) {
        M_SetSprite(&gui->score[0], score / 100000000 + M_DIGIT);
        score %= 100000000;
    }
    M_ShowDigits(&gui->score[1], 8, score, M_DIGIT);
    M_SetSprite(&gui->score[9], stats->continues_used + M_DIGIT);
    Anm_StepVms(gui->score, GUI_SCORE_SPRITE_COUNT);
}

static uint32_t M_ChargeColor(const GUI_SIDE *const gui, const float charge)
{
    const bool odd = (gui->blink.current % 2) != 0;
    if (charge >= 400.0f) {
        return odd ? 0xffffffff : 0xffff0000;
    }
    if (charge >= 300.0f) {
        return odd ? 0xfff0f000 : 0xfff0f0c0;
    }
    if (charge >= 200.0f) {
        return odd ? 0xfff0f000 : 0xffc0c0c0;
    }
    if (charge >= 100.0f) {
        return odd ? 0xfff0f080 : 0xffc0c0c0;
    }
    return 0xffc0c0c0;
}

static uint32_t M_GaugeColor(const float gauge)
{
    if (gauge >= 400.0f) {
        return 0xffc08080;
    }
    if (gauge >= 300.0f) {
        return 0xffb08080;
    }
    if (gauge >= 200.0f) {
        return 0xffa08080;
    }
    return 0xff808080;
}

static void M_ShowGauges(GUI_SIDE *const gui, const PLAYER *const player)
{
    int32_t lives = player->state.lives;
    for (int32_t i = 0; i < GUI_LIFE_SPRITE_COUNT; i++) {
        Anm_Step(&gui->lives[i]);
        M_SetSprite(&gui->lives[i], MIN(lives, 2) + 0x23);
        lives = MAX(lives - 2, 0);
    }
    Anm_StepVms(gui->gauges, GUI_GAUGE_SPRITE_COUNT);
    gui->gauges[0].scale_x = player->shots.gauge * 0.0025f;
    gui->gauges[1].scale_x = player->shots.charge * 0.0025f;
    gui->gauges[1].color = M_ChargeColor(gui, player->shots.charge);
    gui->gauges[0].color = M_GaugeColor(player->shots.gauge);
    M_ShowDigits(&gui->gauges[3], 2, player->state.level, M_DIGIT);
    M_ShowDigits(&gui->gauges[5], 2, player->state.base_level, M_DIGIT);
}

static CHAIN_STATUS M_UpdateSide(void *const arg)
{
    GUI_SIDE *const gui = arg;
    const SIDE_ID side = (SIDE_ID)(gui - m_Sides);
    const PLAYER *const player = &g_Players[side];
    Playfield_SetCamera(side);
    for (int32_t i = 0; i < GUI_COMBO_SPRITE_COUNT; i++) {
        Anm_Step(&gui->combo[i]);
    }
    M_ShowCombo(gui, player);
    M_ShowScore(gui, &g_Session->sides[side]);
    M_ShowGauges(gui, player);
    Anm_StepVms(gui->attack_faces, 2);
    gui->combo_timer.scale_x =
        Timer_GetFloat(&player->combo.bonus_timer) * (1.0f / 105.0f);
    Anm_Step(&gui->combo_timer);
    Anm_Step(&gui->round_sign);
    Anm_Step(&gui->charge[0]);
    M_SetSprite(&gui->charge[1], (int32_t)player->shots.charge / 100 + 0x35);
    Anm_Step(&gui->charge[1]);
    M_SetSprite(&gui->charge[2], (int32_t)player->shots.gauge / 100 + 0x35);
    Anm_Step(&gui->charge[2]);
    Anm_Step(&gui->charge[3]);
    Anm_StepVms(gui->level, GUI_LEVEL_SPRITE_COUNT);
    Anm_StepVms(gui->alarm, 2);
    Anm_StepVms(gui->cpu_timer, GUI_CPU_TIMER_SPRITE_COUNT);
    Anm_Step(&gui->cpu_ready);
    if (M_InStory()) {
        const int32_t lives = (int32_t)g_Session->sides[side].lives;
        for (int32_t i = 0; i < GUI_STORY_LIFE_SPRITE_COUNT; i++) {
            gui->story_lives[i].visible = i < lives;
        }
        Anm_StepVms(gui->story_lives, GUI_STORY_LIFE_SPRITE_COUNT);
    }
    const int32_t wins = MIN(g_Session->match.wins[side], 5);
    for (int32_t i = 0; i < GUI_WIN_SPRITE_COUNT; i++) {
        gui->wins[i].visible = i < wins;
    }
    Anm_StepVms(gui->wins, GUI_WIN_SPRITE_COUNT);
    if (gui->wipe == GUI_WIPE_IN) {
        Timer_TickAt(&gui->wipe_timer, GameTime_GetSpeed());
    } else if (gui->wipe == GUI_WIPE_OUT) {
        Timer_SubAt(&gui->wipe_timer, 1, GameTime_GetSpeed());
        if (gui->wipe_timer.current <= 0) {
            gui->wipe = GUI_WIPE_NONE;
        }
    }
    Timer_TickAt(&gui->blink, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static RESULT M_AddedSide(void *const arg)
{
    GUI_SIDE *const gui = arg;
    FAIL_IF(
        Anm_GetScript(GUI_FRONT_SPRITE) == nullptr, "front.anm is not loaded");
    for (int32_t i = 0; i < GUI_COMBO_SPRITE_COUNT; i++) {
        M_Start(&gui->combo[i], i + 7);
        gui->combo[i].pos_offset = gui->combo[i].pos;
    }
    for (int32_t i = 0; i < GUI_LIFE_SPRITE_COUNT; i++) {
        M_Start(&gui->lives[i], i + 0x23);
    }
    for (int32_t i = 0; i < GUI_GAUGE_SPRITE_COUNT; i++) {
        M_Start(&gui->gauges[i], i + 0x34);
    }
    for (int32_t i = 0; i < GUI_SCORE_SPRITE_COUNT; i++) {
        M_Start(&gui->score[i], i + 0x14);
    }
    M_Start(&gui->combo_timer, 0x3b);
    if (M_InStory()) {
        for (int32_t i = 0; i < GUI_STORY_LIFE_SPRITE_COUNT; i++) {
            M_Start(&gui->story_lives[i], i + 0x28);
        }
    }
    for (int32_t i = 0; i < GUI_WIN_SPRITE_COUNT; i++) {
        M_Start(&gui->wins[i], i + 0x2f);
    }
    Timer_Set(&gui->blink, 0);
    memset(&gui->round_sign, 0, sizeof(gui->round_sign));
    return OK;
}

RESULT Gui_RegisterSide(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    memset(&m_Sides[side], 0, sizeof(m_Sides[side]));
    Chain_InitElem(&m_SideElems[side], M_UpdateSide, &m_Sides[side]);
    m_SideElems[side].added = M_AddedSide;
    return Chain_AddCalc(
        &m_SideElems[side], (int16_t)(M_SIDE_CALC_PRIORITY + side));
}

void Gui_RemoveSide(const SIDE_ID side)
{
    Chain_Remove(&m_SideElems[side]);
}

void Gui_StartRoundSign(void)
{
    M_Start(&m_Sides[SIDE_P1].round_sign, 0x43);
    M_Start(&m_Sides[SIDE_P2].round_sign, 0x43);
}

void Gui_ShowCharge(const SIDE_ID side)
{
    for (int32_t i = 0; i < GUI_CHARGE_SPRITE_COUNT; i++) {
        M_Start(&m_Sides[side].charge[i], 0x44 + i);
    }
    m_Sides[side].charge_shown = true;
}

void Gui_HideCharge(const SIDE_ID side)
{
    for (int32_t i = 0; i < GUI_CHARGE_SPRITE_COUNT; i++) {
        m_Sides[side].charge[i].pending_interrupt = 1;
    }
    m_Sides[side].charge_shown = false;
}

void Gui_ShowLevel(const SIDE_ID side, const int32_t level)
{
    for (int32_t i = 0; i < GUI_LEVEL_SPRITE_COUNT; i++) {
        M_Start(&m_Sides[side].level[i], 0x48 + i);
    }
    M_SetSprite(&m_Sides[side].level[2], level + M_SMALL_DIGIT);
}

void Gui_ShowAlarm(const SIDE_ID side, const GUI_ALARM alarm)
{
    M_Start(&m_Sides[side].alarm[0], 0x4b);
    M_Start(&m_Sides[side].alarm[1], 0x4c + alarm);
}

void Gui_ShowCpuReady(const SIDE_ID side)
{
    M_Start(&m_Sides[side].cpu_ready, 0x4e);
}

void Gui_ShowAttackFaces(const SIDE_ID side, const int32_t script)
{
    for (int32_t i = 0; i < 2; i++) {
        Anm_StartScriptAtOrigin(&m_Sides[side].attack_faces[i], script + i);
    }
}

void Gui_ShowCpuTimer(const SIDE_ID side, const int32_t frames)
{
    for (int32_t i = 0; i < GUI_CPU_TIMER_SPRITE_COUNT; i++) {
        M_Start(&m_Sides[side].cpu_timer[i], 0x4f + i);
    }
    Gui_SetCpuTimer(side, frames);
}

void Gui_SetCpuTimer(const SIDE_ID side, const int32_t frames)
{
    ANM_VM *const digits = m_Sides[side].cpu_timer;
    if (frames < 0) {
        memset(digits, 0, sizeof(m_Sides[side].cpu_timer));
        return;
    }
    const int32_t seconds = frames / 60;
    if (seconds / 100 == 0) {
        memset(&digits[0], 0, sizeof(digits[0]));
    } else {
        M_SetSprite(&digits[0], seconds / 100 + M_SMALL_DIGIT);
    }
    M_SetSprite(&digits[1], seconds / 10 % 10 + M_SMALL_DIGIT);
    M_SetSprite(&digits[2], seconds % 10 + M_SMALL_DIGIT);
    const int32_t hundredths = frames % 60 * 100 / 60;
    M_SetSprite(&digits[4], hundredths / 10 + M_SMALL_DIGIT);
    M_SetSprite(&digits[5], hundredths % 10 + M_SMALL_DIGIT);
}
