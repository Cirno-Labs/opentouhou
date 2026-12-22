#include "th08/spell_card.h"

#include "th08/ascii.h"
#include "th08/bullet_pool.h"
#include "th08/enemy.h"
#include "th08/engine_config.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/note.h"

#include <string.h>

// Runs the spell card manager (spellcard.cpp), which th07 spread over its
// enemies, interface and stage.

#define M_CALC_PRIORITY 12
#define M_DRAW_PRIORITY 15
#define M_BACKGROUND_SLOT 0xf
#define M_FACE_SLOT(face) (0x10 + (face))
#define M_BACKGROUND_SPRITE 0x8c0 // face_cdbg.anm's sprites and scripts
#define M_TEXT_SCRIPT 0x700 // text.anm's
#define M_DIGIT_SPRITE 0x88 // of ascii.anm, plus the digit
#define M_EFFECT_SPRITE(n) (EFFECT_FIRST_SCRIPT + (n))
#define M_NAME_FONT_SIZE 15
#define M_TIME_ORB_ITEMS 7 // dropped at most on each side per frame
#define M_FIRST_LAST_WORD_FACE 0xd6

// Lists the bosses' faces of each stage, the second for its last boss when
// it has two.
static const char *const m_BossFacePaths[STAGE_COUNT][2] = {
    [STAGE_1] = { "face_st01.anm", nullptr },
    [STAGE_2] = { "face_st02.anm", nullptr },
    [STAGE_3] = { "face_st03.anm", nullptr },
    [STAGE_4A] = { "face_st04a.anm", nullptr },
    [STAGE_4B] = { "face_st04b.anm", nullptr },
    [STAGE_5] = { "face_st05.anm", "face_st05b.anm" },
    [STAGE_6A] = { "face_st06.anm", nullptr },
    [STAGE_6B] = { "face_st06.anm", "face_st07.anm" },
    [STAGE_EXTRA] = { "face_st08m.anm", "face_st08.anm" },
};

// Lists the faces of each team, human then youkai.
static const char *const m_TeamFacePaths[4][2] = {
    { "face_rm00.anm", "face_yk00.anm" },
    { "face_mr00.anm", "face_al00.anm" },
    { "face_sk00.anm", "face_rs00.anm" },
    { "face_ym00.anm", "face_yy00.anm" },
};

// Lists the faces of the Last Words from M_FIRST_LAST_WORD_FACE on that
// stage 4A practises, nullptr where the stage's own shows.
static const char *const m_LastWordFacePaths[] = {
    nullptr,         nullptr,         "face_sksp.anm", "face_ymsp.anm",
    "face_alsp.anm", "face_rssp.anm", "face_yysp.anm", "face_yksp.anm",
};

static SPELL_CARD m_SpellCard;
const SPELL_CARD *const g_SpellCard = &m_SpellCard;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static bool M_KeepsFiles(void)
{
    return g_Session->run.stage_cleared;
}

static bool M_Practises(const int32_t card)
{
    return g_Session->run.in_spell_card_practice
        && g_Session->run.practice_spell_card == card;
}

static bool M_PractisesIn(const int32_t first, const int32_t last)
{
    const int32_t card = g_Session->run.practice_spell_card;
    return g_Session->run.in_spell_card_practice && card >= first
        && card <= last;
}

static RESULT M_LoadFace(const int32_t face, const char *const path)
{
    return Anm_Load(M_FACE_SLOT(face), path, GUI_FACE_FIRST_SPRITE(face));
}

// Returns the boss face of the practised card, or nullptr for none.
static const char *M_PracticeFacePath(const int32_t stage)
{
    switch (stage) {
    case STAGE_1:
        return "face_st01sp.anm";
    case STAGE_2:
        return "face_st02sp.anm";
    case STAGE_3:
        return "face_st03sp.anm";
    case STAGE_4A: {
        const int32_t last_word =
            g_Session->run.practice_spell_card - M_FIRST_LAST_WORD_FACE;
        const int32_t count = (int32_t)ARRAY_SIZE(m_LastWordFacePaths);
        if (last_word >= 0 && last_word < count
            && m_LastWordFacePaths[last_word] != nullptr) {
            return m_LastWordFacePaths[last_word];
        }
        return "face_st04asp.anm";
    }
    case STAGE_4B:
        return "face_st04bsp.anm";
    case STAGE_5:
        return M_Practises(0xd4) ? "face_st05msp.anm" : "face_st05sp.anm";
    case STAGE_6A:
        return "face_st06sp.anm";
    case STAGE_6B:
        if (M_PractisesIn(0x93, 0x96)) {
            return "face_st06sp.anm";
        }
        return "face_st07sp.anm";
    case STAGE_EXTRA:
        if (M_PractisesIn(0xbf, 0xc1) || M_Practises(0xd5)) {
            return "face_st08msp.anm";
        }
        if (M_PractisesIn(0xc2, 0xcc) || M_Practises(0xd3)) {
            return "face_st08sp.anm";
        }
        return nullptr;
    default:
        return "face_st03.anm";
    }
}

static RESULT M_LoadFaces(void)
{
    const bool practice = g_Session->run.in_spell_card_practice;
    if (!M_KeepsFiles()) {
        MUST(Anm_Load(M_BACKGROUND_SLOT, "face_cdbg.anm", M_BACKGROUND_SPRITE));
        if (!practice) {
            const uint8_t shot = g_Session->run.character;
            const int32_t team =
                shot < SHOT_TYPE_REIMU ? shot : (shot - SHOT_TYPE_REIMU) / 2;
            MUST(M_LoadFace(0, m_TeamFacePaths[team][0]));
            MUST(M_LoadFace(1, m_TeamFacePaths[team][1]));
        }
    }
    const int32_t stage = g_Session->run.stage;
    if (practice) {
        const char *const path = M_PracticeFacePath(stage);
        return path != nullptr ? M_LoadFace(2, path) : OK;
    }
    FAIL_IF(stage < 0 || stage >= STAGE_COUNT, "no stage %d", stage);
    MUST(M_LoadFace(2, m_BossFacePaths[stage][0]));
    if (m_BossFacePaths[stage][1] != nullptr) {
        MUST(M_LoadFace(3, m_BossFacePaths[stage][1]));
    }
    return OK;
}

// Stops the script of vm and hides it.
static void M_Hide(ANM_VM *const vm)
{
    vm->script = nullptr;
    vm->shown = false;
}

static void M_Release(void)
{
    Anm_Free(M_FACE_SLOT(2));
    Anm_Free(M_FACE_SLOT(3));
    if (!M_KeepsFiles()) {
        Anm_Free(M_BACKGROUND_SLOT);
        Anm_Free(M_FACE_SLOT(0));
        Anm_Free(M_FACE_SLOT(1));
    }
}

static RESULT M_Added(void *const arg)
{
    SPELL_CARD *const sc = &m_SpellCard;
    memset(sc, 0, sizeof(*sc));
    const RESULT result = M_LoadFaces();
    if (!IS_OK(result)) {
        M_Release();
        return result;
    }
    SPELL_CARD_BOMB_BANNER *const bomb = &sc->bomb_banner;
    SPELL_CARD_SPELL_BANNER *const spell = &sc->spell_banner;
    if (!g_Session->run.in_spell_card_practice) {
        Anm_StartScript(&bomb->portrait, GUI_FACE_FIRST_SPRITE(0));
        Anm_StartScript(&spell->portrait, GUI_FACE_FIRST_SPRITE(0));
    }
    Anm_StartScript(&bomb->name, M_TEXT_SCRIPT + 4);
    Anm_StartScript(&spell->name, M_TEXT_SCRIPT + 5);
    Anm_StartScript(&bomb->bar, 1);
    Anm_StartScript(&spell->bar, 0);
    Anm_StartScript(&spell->score_bar, 2);
    Anm_StartScript(&spell->score_digit, 4);
    M_Hide(&bomb->portrait);
    M_Hide(&bomb->glow);
    M_Hide(&bomb->frame);
    M_Hide(&bomb->name);
    M_Hide(&spell->portrait);
    M_Hide(&spell->name);
    bomb->name.font_width = M_NAME_FONT_SIZE;
    bomb->name.font_height = M_NAME_FONT_SIZE;
    spell->name.font_width = M_NAME_FONT_SIZE;
    spell->name.font_height = M_NAME_FONT_SIZE;
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_Release();
    Chain_Remove(&m_DrawElem);
}

// Starts a move of vm's x and y from from to to over frames. A ring reads
// its radius from x and its y radius or wave from y.
static void M_StartMove(
    ANM_VM *const vm, const int32_t frames, const ANM_EASE ease,
    const VEC2 from, const VEC2 to)
{
    Timer_Set(&vm->interp_time[ANM_INTERP_POS], 0);
    vm->interp_length[ANM_INTERP_POS] = frames;
    vm->interp_ease[ANM_INTERP_POS] = (uint8_t)ease;
    vm->move_from.x = from.x;
    vm->move_to.x = to.x;
    vm->move_from.y = from.y;
    vm->move_to.y = to.y;
}

// Starts a scaling of vm's width from from to to over frames.
static void M_StartScale(
    ANM_VM *const vm, const int32_t frames, const float from, const float to)
{
    Timer_Set(&vm->interp_time[ANM_INTERP_SCALE], 0);
    vm->interp_length[ANM_INTERP_SCALE] = frames;
    vm->interp_ease[ANM_INTERP_SCALE] = ANM_EASE_IN2;
    vm->scale_from.x = from;
    vm->scale_to.x = to;
}

// Pays the bonus and the time orbs of the last capture.
static void M_PayBonus(SPELL_CARD *const sc)
{
    Gui_ShowSpellCardBonus(sc->captured_bonus);
    Session_AddScore(sc->captured_bonus);
    sc->bonus_pending = false;
}

static void M_ShowSpellName(
    SPELL_CARD *const sc, const int32_t face, const char *const name,
    const int32_t sprite)
{
    SPELL_CARD_BOMB_BANNER *const bomb = &sc->bomb_banner;
    SPELL_CARD_SPELL_BANNER *const spell = &sc->spell_banner;
    if (face >= 0) {
        const int32_t first = SpellCard_FaceSprite(2);
        Anm_StartScript(&spell->portrait, first);
        Anm_SetSprite(&spell->portrait, first + face);
    }
    // The spell card starts the bomb banner's glow and frame, with the
    // scripts of the spell card's.
    Anm_StartScript(&bomb->glow, M_BACKGROUND_SPRITE + 1);
    Anm_SetSprite(&bomb->glow, M_BACKGROUND_SPRITE + sprite);
    Anm_StartScript(&bomb->frame, M_BACKGROUND_SPRITE + 3);
    Anm_SetSprite(&bomb->frame, M_BACKGROUND_SPRITE + sprite);
    const uint32_t color = COLOR_ARGB(0x00, 0xff, 0xf0, 0xf0);
    if (M_PractisesIn(SPELL_CARD_FIRST_LAST_WORD, SPELL_CARD_COUNT - 1)) {
        Anm_StartScript(&spell->name, M_TEXT_SCRIPT + 6);
        for (int32_t i = 0; i < 2; i++) {
            ANM_VM *const vm = &spell->last_word_names[i];
            Anm_StartScript(vm, M_TEXT_SCRIPT + 7 + i);
            Result_Log(
                Anm_RenderTextRightAligned(vm, color, 0, "%s", name),
                LOG_LEVEL_WARNING);
        }
    } else {
        Anm_StartScript(&spell->name, M_TEXT_SCRIPT + 5);
    }
    Result_Log(
        Anm_RenderTextRightAligned(&spell->name, color, 0, "%s", name),
        LOG_LEVEL_WARNING);
    spell->bar.pending_interrupt = 1;
    if (!sc->name_only) {
        spell->score_bar.pending_interrupt = 1;
    }
    Sound_PlayEffect(SOUND_EFFECT_CARD);
    Gui_RedrawHud(2);
}

// Starts the ring around the boss, which closes in from 256 out.
static void M_StartEffect(SPELL_CARD *const sc)
{
    const bool last_spell =
        g_Session->fight.last_spell != SESSION_LAST_SPELL_NONE;
    const ENEMY *const enemy = sc->enemy;
    const EFFECT_TYPE type = last_spell ? EFFECT_RING + 17 : EFFECT_RING + 4;
    EFFECT *const effect =
        EffectPool_SpawnReserved(type, enemy->move.pos, 1, COLOR_WHITE);
    M_StartMove(
        &effect->vm, 100, ANM_EASE_OUT4, (VEC2) { 8.0f, 64.0f },
        (VEC2) { 256.0f, 0.0f });
    effect->vm.pos.y = 64.0f;
    effect->pos = enemy->move.pos;
    effect->ring.segments = 0x40;
    effect->angle = 0.0f;
    effect->radius = 256.0f;
    effect->ring.width = 15.0f;
    effect->ring.waves = 6.0f;
    sc->effect = effect;
}

void SpellCard_Start(
    const int32_t card, const char *const name, const int32_t face,
    const uint32_t bonus, ENEMY *const enemy, const char *const comment,
    const char *const note, const char *const note2)
{
    SPELL_CARD *const sc = &m_SpellCard;
    sc->captured = false;
    sc->active = true;
    sc->capture = true;
    sc->timed_out = false;
    sc->effect_fixed = false;
    sc->bombed = false;
    sc->name_only = false;
    sc->card = card;
    sc->enemy = enemy;
    sc->enemy_index = enemy->index;
    sc->bonus = bonus;
    sc->start_bonus =
        enemy->flags.keep_spell_card ? SPELL_CARD_KEPT_BONUS : bonus;
    const int32_t seconds = enemy->callbacks.time / 60;
    ASSERT(seconds > 0);
    sc->bonus_step = (bonus - bonus / 7) / (uint32_t)seconds;
    Timer_Set(&sc->time_left, enemy->callbacks.time);
    Timer_Set(&sc->time_limit, enemy->callbacks.time);
    sc->name = name;
    Note_Remove();
    M_ShowSpellName(sc, face, EngineConfig_GetSpellName(card, name), 0);
    BulletPool_ClearAllToItems();
    Stage_StartSpellCard();
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    sc->name_color = COLOR_ARGB(0x80, 0x80, 0x80, 0x80);
    if (sc->bonus_pending) {
        sc->capture_effect = nullptr;
        M_PayBonus(sc);
        if (sc->time_orb_bonus > 0) {
            Session_AddTimeOrbs(sc->time_orb_bonus);
            sc->time_orb_bonus = 0;
        }
    }
    sc->bonus_frozen = false;
    M_StartEffect(sc);
    sc->last_spell = g_Session->fight.last_spell != SESSION_LAST_SPELL_NONE;
    Gui_RedrawBombs(3);
    Gui_RedrawLives(3);
    if (g_Session->run.in_spell_card_practice) {
        sc->note = note;
        sc->note2 = note2;
    }
    Progress_AddSpellCardAttempt(card, name, comment);
}

void SpellCard_StartNameOnly(const char *const name)
{
    SPELL_CARD *const sc = &m_SpellCard;
    sc->name_only = true;
    sc->active = false;
    M_ShowSpellName(sc, -1, name, 1);
}

void SpellCard_EndName(void)
{
    SPELL_CARD_SPELL_BANNER *const spell = &m_SpellCard.spell_banner;
    spell->name.pending_interrupt = 1;
    spell->bar.pending_interrupt = 2;
    if (!m_SpellCard.name_only) {
        spell->score_bar.pending_interrupt = 2;
    }
}

// Returns the time orbs that a capture adds: 1000 within the first
// seventh of the time limit, falling to 100 at 3 seconds left, or 700 for
// a boss that keeps its spell card.
static int32_t M_TimeOrbBonus(const SPELL_CARD *const sc)
{
    if (sc->enemy->flags.keep_spell_card) {
        return 700;
    }
    const int32_t limit = sc->time_limit.current;
    const int32_t left = sc->time_left.current;
    const int32_t full = limit - limit / 7;
    if (left >= full) {
        return 1000;
    }
    if (left >= 180) {
        return (left - 180) * 900 / (full - 180) + 100;
    }
    return 100;
}

static void M_Capture(SPELL_CARD *const sc)
{
    sc->captured_bonus = (int32_t)sc->bonus;
    sc->time_orb_bonus = M_TimeOrbBonus(sc);
    sc->captured = true;
    Progress_AddSpellCardCapture(
        sc->card, (int32_t)sc->bonus, sc->note != nullptr ? sc->note : "",
        sc->note2 != nullptr ? sc->note2 : "");
    Session_AddSpellCardCapture();
    Session_DrawChecksumKeys();
}

// Hands the ring over to capture_effect, which widens it to 256 and
// closes it in onto the player.
static void M_StartCaptureEffect(SPELL_CARD *const sc)
{
    EFFECT *const effect = sc->effect;
    ANM_VM *const vm = &effect->vm;
    const VEC2 from = { effect->radius, effect->ring.radius_y };
    M_StartMove(vm, 30, ANM_EASE_OUT4, from, (VEC2) { 256.0f, 0.0f });
    vm->pos.x = effect->radius;
    vm->pos.y = effect->ring.radius_y;
    Timer_Set(&vm->interp_time[ANM_INTERP_COLOR], 0);
    vm->interp_length[ANM_INTERP_COLOR] = 60;
    vm->interp_ease[ANM_INTERP_COLOR] = ANM_EASE_IN4;
    vm->color_from = vm->color;
    vm->color_to = COLOR_ARGB(0x20, 0xd0, 0x80, 0xa0);
    effect->ring.waves = 6.0f;
    Timer_Set(&effect->timer, 0);
    sc->capture_effect = effect;
    sc->effect = nullptr;
    Sound_PlayEffect(SOUND_EFFECT_CARD_GET);
}

void SpellCard_End(void)
{
    SPELL_CARD *const sc = &m_SpellCard;
    Ascii_SetRing(0, g_AsciiText->ring_radius);
    if (sc->active) {
        bool captured = false;
        sc->active = false;
        SpellCard_EndName();
        if (!sc->timed_out) {
            int32_t bonus = BulletPool_ClearAllWithBonus(8000, true);
            bonus = EnemyPool_ClearForBonus(8000, bonus);
            if (bonus != 0) {
                Session_AddScore(bonus);
                Gui_ShowBonusPopup(bonus);
            }
            if (sc->capture) {
                M_Capture(sc);
                captured = true;
            }
        }
        if (sc->effect != nullptr) {
            if (!captured) {
                Session_SetLastSpell(SESSION_LAST_SPELL_NONE);
                sc->effect->active = false;
                sc->effect = nullptr;
                Gui_ShowSpellFailedPopup(sc->last_spell);
            } else {
                sc->bonus_pending = true;
                if (g_Session->fight.last_spell != SESSION_LAST_SPELL_NONE) {
                    Session_SetLastSpell(SESSION_LAST_SPELL_CAPTURED);
                }
                M_StartCaptureEffect(sc);
            }
        }
        Player_SetBombCooldown(16);
        Player_MakeInvulnerable(70);
        Gui_RedrawBombs(3);
        Gui_RedrawLives(3);
        Sound_PlayEffect(SOUND_EFFECT_SHOT_0_ALT);
        Stage_EndSpellCard();
    }
    if (sc->enemy != nullptr) {
        sc->enemy->flags.keep_spell_card = false;
    }
    sc->enemy = nullptr;
    sc->bonus_frozen = false;
}

void SpellCard_Abort(void)
{
    m_SpellCard.active = false;
    SpellCard_EndName();
}

void SpellCard_ShowBombName(
    const int32_t face, const char *const name, const int32_t sprite)
{
    SPELL_CARD_BOMB_BANNER *const bomb = &m_SpellCard.bomb_banner;
    if (face == 0 || face == 1) {
        const int32_t first = GUI_FACE_FIRST_SPRITE(face);
        Anm_StartScript(&bomb->portrait, first);
        Anm_SetSprite(&bomb->portrait, first);
    }
    Anm_StartScript(&bomb->glow, M_BACKGROUND_SPRITE);
    Anm_StartScript(&bomb->frame, M_BACKGROUND_SPRITE + 2);
    Anm_SetSprite(&bomb->glow, M_BACKGROUND_SPRITE + sprite);
    Anm_SetSprite(&bomb->frame, M_BACKGROUND_SPRITE + sprite);
    Anm_StartScript(&bomb->name, M_TEXT_SCRIPT + 4);
    const uint32_t color = COLOR_ARGB(0x00, 0xf0, 0xf0, 0xff);
    Result_Log(
        Anm_RenderText(&bomb->name, color, 0, "%s", name), LOG_LEVEL_WARNING);
    bomb->bar.pending_interrupt = 1;
    Sound_PlayEffect(SOUND_EFFECT_CARD);
    Gui_RedrawHud(2);
}

void SpellCard_EndBombName(void)
{
    m_SpellCard.bomb_banner.name.pending_interrupt = 1;
    m_SpellCard.bomb_banner.bar.pending_interrupt = 2;
}

void SpellCard_AddBonus(const int32_t amount)
{
    SPELL_CARD *const sc = &m_SpellCard;
    if (sc->bonus_frozen) {
        return;
    }
    sc->bonus += (uint32_t)amount;
    if (sc->bonus >= sc->start_bonus) {
        sc->bonus = sc->start_bonus;
    } else {
        sc->bonus_step += (uint32_t)(amount / 120);
    }
}

void SpellCard_TimeOut(void)
{
    m_SpellCard.capture = false;
    m_SpellCard.timed_out = true;
    m_SpellCard.bonus = 0;
}

void SpellCard_LoseCapture(void)
{
    m_SpellCard.capture = false;
    m_SpellCard.bonus = 0;
}

void SpellCard_LoseCaptureToBomb(void)
{
    m_SpellCard.capture = false;
    m_SpellCard.bonus = 0;
    m_SpellCard.bombed = m_SpellCard.active;
}

void SpellCard_KeepBonus(void)
{
    m_SpellCard.start_bonus = SPELL_CARD_KEPT_BONUS;
}

void SpellCard_FreezeBonus(const bool frozen)
{
    m_SpellCard.bonus_frozen = frozen;
}

void SpellCard_FixEffect(const bool fixed)
{
    m_SpellCard.effect_fixed = fixed;
}

void SpellCard_SetEffectPos(const VEC3 pos)
{
    m_SpellCard.effect->pos = pos;
}

void SpellCard_SwapBossFaces(void)
{
    m_SpellCard.boss_faces_swapped = !m_SpellCard.boss_faces_swapped;
}

int32_t SpellCard_FaceSprite(const int32_t face)
{
    ASSERT(face >= 0 && face < 4);
    const bool boss = face >= 2;
    const bool swapped = boss && m_SpellCard.boss_faces_swapped;
    return GUI_FACE_FIRST_SPRITE(swapped ? face ^ 1 : face);
}

// Fades the name out while the player is under it, in the top right
// corner, and back in after.
static void M_FadeName(SPELL_CARD *const sc)
{
    uint32_t alpha = sc->name_color >> 24;
    if (g_Player->pos.x >= 64.0f && g_Player->pos.y < 64.0f) {
        if (alpha > 0x20) {
            alpha -= 4;
        }
    } else if (alpha < 0x80) {
        alpha += 4;
    }
    sc->name_color = (sc->name_color & 0x00ffffffu) | alpha << 24;
}

// Runs the ring around the boss and lowers the bonus.
static void M_UpdateActive(SPELL_CARD *const sc)
{
    ENEMY *const enemy = sc->enemy;
    if (!enemy->flags.active || sc->enemy_index != enemy->index) {
        SpellCard_Abort();
    }
    M_FadeName(sc);
    EFFECT *const effect = sc->effect;
    if (sc->capture) {
        if (!sc->bonus_frozen && !enemy->flags.keep_spell_card) {
            const float step =
                (float)(sc->bonus_step / 60) * GameTime_GetSpeed();
            sc->bonus -= (uint32_t)X87_Ftol(step);
            sc->bonus -= sc->bonus % 10;
        }
    } else if (effect->vm.sprite == M_EFFECT_SPRITE(0xdd)) {
        Anm_SetSprite(&effect->vm, M_EFFECT_SPRITE(0xde));
        effect->vm.scale_to.x = 4.0f;
        effect->vm.scale_x = 4.0f;
    }
    if (effect->ring.waves != 0.0f) {
        effect->ring.radius_y = effect->vm.pos.y;
        if (effect->ring.radius_y == 0.0f) {
            effect->ring.waves = 0.0f;
        }
    }
    if (effect->vm.interp_length[ANM_INTERP_POS] == 0) {
        M_StartMove(
            &effect->vm, enemy->callbacks.time - 100, ANM_EASE_LINEAR,
            (VEC2) { 256.0f, 0.0f }, (VEC2) { 8.0f, 0.0f });
    }
    if (!sc->effect_fixed) {
        const VEC3 boss = Vec3_Add(enemy->move.pos, enemy->move.origin);
        const VEC3 to_boss = Vec3_Sub(boss, effect->origin);
        const VEC3 offset = Vec3_Scale(to_boss, 1.0f / 16.0f);
        effect->origin = Vec3_Add(offset, effect->origin);
        effect->origin.z = 0.0f;
    }
    const bool last_spell = sc->active && sc->last_spell;
    effect->angle = Angle_AddNormalize(
        effect->angle, last_spell ? -0.031415928f : 0.015707964f);
}

// Drops up to M_TIME_ORB_ITEMS time orbs at angle on the ring, 128 out.
static void M_DropTimeOrbs(
    const EFFECT *const effect, const float angle, const int32_t count)
{
    VEC3 pos = {};
    X87_SinCosScale(angle, 128.0f, &pos.x, &pos.y);
    pos = Vec3_Add(pos, effect->origin);
    pos.z = 0.0f;
    for (int32_t i = 0; i < count; i++) {
        ItemPool_Spawn(pos, ITEM_GRAZE_TIME_ORB, ITEM_FALLING);
    }
}

static void M_DropTimeOrbPair(SPELL_CARD *const sc)
{
    const EFFECT *const effect = sc->capture_effect;
    float angle = (Timer_GetFloat(&effect->timer) - 10.0f) * MATH_TWO_PI / 40.0f
        - MATH_HALF_PI;
    angle = Angle_AddNormalize(angle, 0.0f);
    int32_t count = MIN(sc->time_orb_bonus, M_TIME_ORB_ITEMS);
    M_DropTimeOrbs(effect, angle, count);
    sc->time_orb_bonus -= count;
    angle = Angle_AddNormalize(angle, MATH_PI);
    count = MIN(sc->time_orb_bonus, M_TIME_ORB_ITEMS);
    // The original drops six on the second side, whatever it counts.
    M_DropTimeOrbs(effect, angle, 6);
    sc->time_orb_bonus -= count;
    if (sc->time_orb_bonus < 0) {
        sc->time_orb_bonus = 0;
    }
}

// Closes the ring of the capture in onto the player, dropping the time
// orbs on the way, and pays the bonus as it ends.
static void M_UpdateCapture(SPELL_CARD *const sc)
{
    EFFECT *effect = sc->capture_effect;
    const int32_t frame = effect->timer.current;
    if (frame == 30) {
        M_StartScale(&effect->vm, 20, effect->ring.width, 64.0f);
        const VEC2 from = { effect->radius, effect->ring.radius_y };
        M_StartMove(
            &effect->vm, 100, ANM_EASE_OUT2, from, (VEC2) { 0.0f, 60.0f });
        effect->vm.pos.x = effect->radius;
        effect->vm.pos.y = effect->ring.radius_y;
    } else if (frame == 60) {
        M_StartScale(&effect->vm, 70, effect->ring.width, 0.0f);
    } else if (frame == 130) {
        effect->active = false;
        sc->capture_effect = nullptr;
        effect = nullptr;
        M_PayBonus(sc);
        if (sc->time_orb_bonus > 0) {
            Session_AddTimeOrbs(sc->time_orb_bonus);
            Session_AddMaxPointValue(sc->time_orb_bonus * 10);
            sc->time_orb_bonus = 0;
        }
    }
    if (effect == nullptr) {
        return;
    }
    const float speed = frame <= 80 ? 1.0f / 16.0f : 1.0f / 4.0f;
    const VEC3 offset =
        Vec3_Scale(Vec3_Sub(g_Player->pos, effect->origin), speed);
    effect->origin = Vec3_Add(offset, effect->origin);
    effect->origin.z = 0.0f;
    effect->angle = Angle_AddNormalize(
        effect->angle, frame <= 80 ? -0.015707964f : -0.05235988f);
    effect->ring.radius_y = effect->vm.pos.y;
    if (frame > 8 && sc->time_orb_bonus > 0) {
        M_DropTimeOrbPair(sc);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    SPELL_CARD *const sc = &m_SpellCard;
    if (g_Session->fight.deathbomb_freeze || g_Session->fight.frozen) {
        return CHAIN_CONTINUE;
    }
    if (sc->active) {
        M_UpdateActive(sc);
    } else if (sc->capture_effect != nullptr) {
        M_UpdateCapture(sc);
    }
    SPELL_CARD_BOMB_BANNER *const bomb = &sc->bomb_banner;
    SPELL_CARD_SPELL_BANNER *const spell = &sc->spell_banner;
    Anm_Step(&bomb->portrait);
    Anm_Step(&bomb->glow);
    Anm_Step(&bomb->frame);
    Anm_Step(&bomb->name);
    Anm_Step(&bomb->bar);
    Anm_Step(&spell->portrait);
    Anm_Step(&spell->name);
    Anm_StepVms(spell->last_word_names, 2);
    Anm_Step(&spell->bar);
    Anm_Step(&spell->score_bar);
    Timer_SubAt(&sc->time_left, 1, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

// Draws digit with its sprite of ascii.anm and place as its part: the
// digits share one VM, and each place blends with itself between ticks.
static void M_DrawDigit(
    ANM_VM *const vm, const int32_t digit, const uint32_t place,
    const ANM_DRAW *const draw)
{
    // Keeps the presentation that a new sprite renews, so places pair.
    const uint32_t generation = vm->presentation_generation;
    Anm_SetSprite(vm, M_DIGIT_SPRITE + digit);
    vm->presentation_generation = generation;
    ANM_DRAW placed = *draw;
    placed.part = place;
    Anm_DrawUnrotated(vm, &placed);
}

// Draws count, up to 999, without leading zeros, from vm's position on,
// leaving the place of each zero not drawn, in places place to place + 2.
// started carries over whether a digit was drawn.
static void M_DrawCount(
    ANM_VM *const vm, int32_t count, bool *const started, const uint32_t place,
    const ANM_DRAW *const draw)
{
    if (count > 999) {
        count = 999;
    }
    if (count / 100 != 0) {
        M_DrawDigit(vm, count / 100, place, draw);
        count %= 100;
        *started = true;
    }
    vm->pos.x += 7.0f;
    if (count / 10 != 0 || *started) {
        M_DrawDigit(vm, count / 10, place + 1, draw);
        count %= 10;
    }
    vm->pos.x += 7.0f;
    M_DrawDigit(vm, count % 10, place + 2, draw);
}

// The parts of the score's places: the bonus has 8, each count 3.
enum {
    M_CAPTURES_PLACE = 8,
    M_ATTEMPTS_PLACE = M_CAPTURES_PLACE + 3,
};

// Draws the bonus, then the captures and attempts of the session's shot,
// on the score bar.
static void M_DrawScore(const SPELL_CARD *const sc, const ANM_DRAW *const draw)
{
    const SPELL_CARD_SPELL_BANNER *const spell = &sc->spell_banner;
    ANM_VM digit = spell->score_digit;
    digit.pos = spell->score_bar.pos;
    digit.pos.x -= 40.0f;
    digit.pos.y += 1.0f;
    int32_t bonus = sc->capture ? (int32_t)sc->bonus : 0;
    int32_t divisor = 10000000;
    bool started = false;
    for (int32_t i = 0; i < 8; i++) {
        const int32_t n = bonus / divisor;
        if (n != 0) {
            started = true;
        }
        if (started || divisor == 1) {
            M_DrawDigit(&digit, n, (uint32_t)i, draw);
        }
        digit.pos.x += 7.0f;
        bonus %= divisor;
        divisor /= 10;
    }
    const SPELL_CARD_HISTORY *const history =
        &g_Progress->spell_cards[sc->card];
    const uint8_t shot = g_Session->run.character;
    const bool practice = g_Session->run.in_spell_card_practice;
    digit.pos.x += 32.0f;
    started = false;
    const uint32_t captures =
        practice ? history->practice_captures[shot] : history->captures[shot];
    M_DrawCount(&digit, (int32_t)captures, &started, M_CAPTURES_PLACE, draw);
    digit.pos.x += 13.0f;
    const uint32_t attempts =
        practice ? history->practice_attempts[shot] : history->attempts[shot];
    M_DrawCount(&digit, (int32_t)attempts, &started, M_ATTEMPTS_PLACE, draw);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const SPELL_CARD *const sc = &m_SpellCard;
    const SPELL_CARD_BOMB_BANNER *const bomb = &sc->bomb_banner;
    const SPELL_CARD_SPELL_BANNER *const spell = &sc->spell_banner;
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(g_Playfield->viewport, ANM_VIEW_PLAY_AREA);
    draw.depth_test = GFX_DEPTH_ALWAYS;
    draw.interpolate = true;
    if (bomb->portrait.shown) {
        Anm_DrawUnrotated(&bomb->portrait, &draw);
        Anm_DrawUnrotated(&bomb->glow, &draw);
        Anm_Draw(&bomb->frame, &draw);
    }
    if (spell->portrait.shown) {
        ANM_VM portrait = spell->portrait;
        portrait.pos = Vec3_Add(portrait.pos, portrait.pos_offset);
        Anm_DrawUnrotated(&portrait, &draw);
    }
    if (bomb->name.shown) {
        ANM_VM bar = bomb->bar;
        bar.pos = bomb->name.pos;
        bar.pos.x -= 32.0f;
        Anm_DrawUnrotated(&bar, &draw);
        Anm_Draw(&bomb->name, &draw);
    }
    if (spell->name.shown) {
        Anm_SetColorModulation(sc->name_color);
        ANM_VM bar = spell->bar;
        bar.pos = spell->name.pos;
        Anm_DrawUnrotated(&bar, &draw);
        Anm_Draw(&spell->name, &draw);
        Anm_Draw(&spell->last_word_names[0], &draw);
        Anm_Draw(&spell->last_word_names[1], &draw);
        Anm_DrawUnrotated(&spell->score_bar, &draw);
        if (!sc->name_only) {
            M_DrawScore(sc, &draw);
        }
        Anm_ResetColorModulation();
    }
    return CHAIN_CONTINUE;
}

RESULT SpellCard_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void SpellCard_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}
