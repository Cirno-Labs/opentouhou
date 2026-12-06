#include "th01/stage.h"

#include "th01/audio.h"
#include "th01/bosses/boss.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/items.h"
#include "th01/pellets.h"
#include "th01/random.h"
#include "th01/session.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

typedef struct {
    bool active;
    bool waiting;
    bool boss;
} STAGE_ORB_COMPOSITE;

static STAGE_STATE m_Stage;
static STAGE_ORB_COMPOSITE m_OrbComposite;

const STAGE_STATE *const g_Stage = &m_Stage;

static void M_ScorePopups(const DRAW_TEXT_FONT *const font)
{
    const STAGE_OBJECTS *const objects = g_StageObjects;
    for (int32_t i = 0; i < objects->card_count; i++) {
        STAGE_CARD *const card = &objects->cards[i];
        if (card->score == 0 || card->flip_frame < 15) {
            continue;
        }
        const int16_t popup_y =
            card->flip_frame >= 21 ? card->flip_frame - 20 : 0;
        const int16_t offset = card->score > 10000 //
            ? -8
            : card->score > 1000 //
                ? 0
                : 8;
        if (popup_y != 0) {
            Sprite_Restore16(
                card->left + offset, card->top + 8 - (popup_y - 1), 40, 16);
        }
        if (card->flip_frame >= 28) {
            card->score = 0;
        } else {
            char text[6];
            int32_t count = 0;
            uint32_t value = card->score;
            do {
                text[count++] = (char)('0' + value % 10);
                value /= 10;
            } while (value != 0);
            for (int32_t x = 0; x < count / 2; x++) {
                const char tmp = text[x];
                text[x] = text[count - 1 - x];
                text[count - 1 - x] = tmp;
            }
            text[count] = '\0';
            const DRAW_TEXT_STYLE style = { .weight = DRAW_TEXT_BOLD };
            Draw_Text(
                font, text, card->left + offset, card->top + 8 - popup_y, 7,
                &style);
        }
    }
}

RESULT Stage_ValidateScoreFont(const DRAW_TEXT_FONT *const font)
{
    FAIL_IF(font == nullptr, "Missing stage score font");
    for (uint32_t c = '0'; c <= '9'; c++) {
        const DRAW_TEXT_GLYPH *const glyph = Draw_FindGlyph(font, c);
        FAIL_IF(
            glyph == nullptr || glyph->width != 8,
            "Missing halfwidth stage score digit");
    }
    return OK;
}

void Stage_HitTestCards(void)
{
    const STAGE_OBJECTS *const objects = g_StageObjects;
    STAGE_STATE *const game = &m_Stage;
    for (int32_t i = 0; i < objects->card_count; i++) {
        STAGE_CARD *const card = &objects->cards[i];
        const int32_t dx = card->left - g_Orb->left;
        const int32_t dy = card->top - g_Orb->top;
        if (((dx > -24 && dx < 24 && dy > -24 && dy < 24)
             && card->flag == STAGE_CARD_ALIVE)
            || (g_Player->bomb_damaging
                && g_Player->bomb_frame % (uint32_t)objects->card_count
                    == (uint32_t)i
                && Random_U15() % 4 != 0 && card->flag == STAGE_CARD_ALIVE)) {
            card->flag = STAGE_CARD_FLIPPING;
            const bool lunatic = (DIFFICULTY)g_Session->settings.difficulty
                == DIFFICULTY_LUNATIC;
            card->score = (uint32_t)(g_Session->stage_id / 5 * 100 + 100)
                + (uint32_t)(int32_t)Math16_Wrap(
                      (int32_t)game->combo * game->combo)
                    * (lunatic ? 35u : 20u);
            if (card->score > 25600) {
                card->score = 25600;
            }
            game->score += card->score;
            game->combo = Math16_Wrap(game->combo + 1);
            if (game->maximum_combo < game->combo) {
                game->maximum_combo = game->combo;
            }
            Hud_ScoreAndCombo(m_Stage.score, m_Stage.combo);
            const uint8_t previous_cycle = game->flip_cycle++;
            if (previous_cycle % 10 == 0) {
                const bool bomb = game->flip_cycle >= 140;
                if (bomb) {
                    game->flip_cycle = 1;
                }
                Items_Add(
                    card->left, card->top, bomb && !g_Player->bomb_damaging);
            }
            Audio_PlayEffect(SOUND_EFFECT_HIT);
        }
    }
}

void Stage_UpdateCards(
    const PTN *const sprites, const DRAW_TEXT_FONT *const font)
{
    const STAGE_OBJECTS *const objects = g_StageObjects;
    M_ScorePopups(font);
    int32_t removed = 0;
    for (int32_t i = 0; i < objects->card_count; i++) {
        STAGE_CARD *const card = &objects->cards[i];
        if (card->flag == STAGE_CARD_FLIPPING) {
            if (card->flip_frame < 25 && card->flip_frame % 6 == 0) {
                Video_SelectDrawingPage(1);
                StageObjects_PutBackgroundAndObject(
                    sprites, card->left, card->top,
                    StageObjects_CardImage(card->hp, card->flip_frame), i);
                Video_SelectDrawingPage(0);
                StageObjects_PutBackgroundAndObject(
                    sprites, card->left, card->top,
                    StageObjects_CardImage(card->hp, card->flip_frame), i);
            }
            card->flip_frame++;
            if (card->flip_frame >= 24) {
                if ((DIFFICULTY)g_Session->settings.difficulty
                        == DIFFICULTY_LUNATIC
                    && card->flip_frame == 25) {
                    const STAGE_PELLET_GROUP group =
                        g_Session->stage_id + 1 < 10
                        ? STAGE_PELLET_1_AIMED
                        : STAGE_PELLET_1_RANDOM_NARROW_AIMED;
                    Pellets_AddGroup(
                        g_Session->settings.difficulty, card->left + 12,
                        card->top + 12, (PELLET_GROUP)group, 56);
                }
                if (card->flip_frame >= 30) {
                    card->flag =
                        card->hp == 0 ? STAGE_CARD_REMOVED : STAGE_CARD_ALIVE;
                    card->flip_frame = 0;
                    if (card->hp != 0) {
                        card->hp--;
                    }
                }
            }
        }
        removed += card->flag == STAGE_CARD_REMOVED;
    }
    if (removed == objects->card_count) {
        m_Stage.cleared = true;
        Player_Hit();
    }
}

static void M_Put(
    const PTN *const sprites, const STAGE_OBSTACLE *const obstacle,
    const int32_t image)
{
    Sprite_PtnPut(sprites, image, -1, obstacle->left, obstacle->top);
}

static void M_PutBoth(
    const PTN *const sprites, const STAGE_OBSTACLE *const obstacle,
    const int32_t image)
{
    Video_SelectDrawingPage(1);
    M_Put(sprites, obstacle, image);
    Video_SelectDrawingPage(0);
    M_Put(sprites, obstacle, image);
}

static void M_Turret(
    const PTN *const sprites, STAGE_OBSTACLE *const obstacle, const bool reset)
{
    if ((DIFFICULTY)g_Session->settings.difficulty != DIFFICULTY_EASY) {
        obstacle->frame = Math16_Wrap(obstacle->frame + 1);
    }
    const int16_t interval =
        obstacle->type < STAGE_DATA_TURRET_QUICK_1_AIMED ? 200 : 100;
    if (obstacle->frame >= interval) {
        if (obstacle->turret_flag == 0) {
            M_PutBoth(sprites, obstacle, 24);
            obstacle->turret_flag = 1;
        } else if (obstacle->turret_flag == 1) {
            if (obstacle->frame % 10 == 9) {
                obstacle->turret_flag = 2;
            }
        } else if (obstacle->turret_flag == 2) {
            static const STAGE_PELLET_GROUP groups[] = {
                STAGE_PELLET_1_AIMED,
                STAGE_PELLET_1_RANDOM_NARROW_AIMED,
                STAGE_PELLET_2_SPREAD_WIDE_AIMED,
                STAGE_PELLET_3_SPREAD_WIDE_AIMED,
                STAGE_PELLET_4_SPREAD_WIDE_AIMED,
                STAGE_PELLET_5_SPREAD_WIDE_AIMED,
            };
            Pellets_AddGroup(
                g_Session->settings.difficulty, obstacle->left + 12,
                obstacle->top + 12,
                (PELLET_GROUP)(groups[(obstacle->type - 2) % 6]), 56);
            M_Put(sprites, obstacle, 24);
            obstacle->turret_flag = 3;
        } else {
            obstacle->turret_flag++;
            if (obstacle->turret_flag >= 10) {
                M_PutBoth(sprites, obstacle, 23);
                obstacle->turret_flag = 0;
                obstacle->frame = 0;
            }
        }
    }
    if (reset) {
        obstacle->frame = 0;
        for (int32_t i = 0; i < g_StageObjects->obstacle_count; i++) {
            g_StageObjects->obstacles[i].turret_flag = 0;
        }
    }
}

static void M_Portal(const PTN *const sprites, const int32_t slot)
{
    const STAGE_OBJECTS *const objects = g_StageObjects;
    STAGE_OBSTACLE *const obstacle = &objects->obstacles[slot];
    const ORB *const orb = g_Orb;
    if (objects->portal_active && objects->entered_portal != slot) {
        return;
    }
    if (obstacle->frame != 0) {
        obstacle->frame = Math16_Wrap(obstacle->frame + 1);
    }
    if (obstacle->frame == 0) {
        Orb_EnterPortal();
        obstacle->frame = 1;
        StageObjects_EnterPortal(slot);
        Sprite_Restore16(orb->previous_left, orb->previous_top, 32, 32);
        M_Put(sprites, obstacle, 30);
    } else if (obstacle->frame == 10) {
        Sprite_Restore16(obstacle->left, obstacle->top, 32, 32);
        M_Put(sprites, obstacle, 31);
    } else if (obstacle->frame == 20) {
        Sprite_Restore16(obstacle->left, obstacle->top, 32, 32);
        M_Put(sprites, obstacle, 29);
        int32_t destination = 0;
        int32_t completed_loops = 0;
        while (true) {
            if (objects->obstacles[destination].type == STAGE_DATA_PORTAL
                && Random_U15() % 4 == 0 && destination != slot) {
                break;
            }
            destination++;
            if (completed_loops > 15) {
                destination = slot;
                break;
            } else if (destination >= objects->obstacle_count) {
                destination = 0;
                completed_loops++;
            }
        }
        StageObjects_SetPortalDestination(
            objects->obstacles[destination].left,
            objects->obstacles[destination].top);
        Sprite_Restore16(
            objects->destination_left, objects->destination_top, 32, 32);
        Sprite_PtnPut(
            sprites, 31, -1, objects->destination_left,
            objects->destination_top);
    } else if (obstacle->frame == 30 || obstacle->frame == 40) {
        Sprite_Restore16(
            objects->destination_left, objects->destination_top, 32, 32);
        Sprite_PtnPut(
            sprites, obstacle->frame == 30 ? 30 : 29, -1,
            objects->destination_left, objects->destination_top);
        if (obstacle->frame == 40) {
            Orb_SetVelocityX(Random_U15() % 5);
            const int16_t force = (int16_t)(Random_U15() % 19) - 9;
            Orb_NewForce(ORB_FORCE_IMMEDIATE, force);
            Orb_Teleport(objects->destination_left, objects->destination_top);
        }
    } else if (obstacle->frame == 60) {
        obstacle->frame = 0;
        StageObjects_ClosePortal();
    }
}

static void M_ResetPortals(const PTN *const sprites)
{
    const STAGE_OBJECTS *const objects = g_StageObjects;
    StageObjects_ResetPortals();
    if (g_Orb->in_portal) {
        Sprite_PtnPut(
            sprites, 29, -1, objects->destination_left,
            objects->destination_top);
        Orb_LeavePortal();
    }
}

void Stage_UpdateObstacles(const PTN *const sprites, const bool reset)
{
    const STAGE_OBJECTS *const objects = g_StageObjects;
    const ORB *const orb = g_Orb;
    if (reset) {
        StageObjects_SetVerticalBarActive(false);
    }
    for (int32_t i = 0; i < objects->obstacle_count; i++) {
        STAGE_OBSTACLE *const obstacle = &objects->obstacles[i];
        const int32_t dx = orb->left - obstacle->left;
        const int32_t dy = orb->top - obstacle->top;
        const int32_t ax = dx < 0 ? -dx : dx;
        const int32_t ay = dy < 0 ? -dy : dy;
        if (obstacle->type == STAGE_DATA_BUMPER) {
            if (ax < 24 && ay < 24 && obstacle->frame == 0) {
                obstacle->frame++;
                Orb_SetTop((int16_t)(obstacle->top + (dy <= 0 ? -24 : 24)));
                if (orb->velocity_x == ORB_X_RIGHT_4 && dx < 0) {
                    Orb_SetVelocityX(ORB_X_LEFT_4);
                } else if (orb->velocity_x == ORB_X_LEFT_4 && dx > 0) {
                    Orb_SetVelocityX(ORB_X_RIGHT_4);
                }
                Orb_NewForce(ORB_FORCE_SURFACE, 1.5);
            }
            if (obstacle->frame != 0) {
                obstacle->frame = Math16_Wrap(obstacle->frame + 1);
                if (obstacle->frame >= 8) {
                    obstacle->frame = 0;
                }
            }
            if (reset) {
                obstacle->frame = 0;
            }
            continue;
        }
        if (obstacle->type >= STAGE_DATA_TURRET_SLOW_1_AIMED
            && obstacle->type <= STAGE_DATA_TURRET_QUICK_5_SPREAD_WIDE_AIMED) {
            M_Turret(sprites, obstacle, reset);
            continue;
        }
        if (obstacle->type == STAGE_DATA_PORTAL) {
            if ((ax < 24 && ay < 24) || obstacle->frame != 0) {
                M_Portal(sprites, i);
            }
            if (reset) {
                obstacle->frame = 0;
                M_ResetPortals(sprites);
            }
            continue;
        }
        bool collision = false;
        switch (obstacle->type) {
        case STAGE_DATA_BAR_TOP:
            collision = ax < 32 && dy < 0 && dy >= -32;
            break;
        case STAGE_DATA_BAR_BOTTOM:
            collision = ax < 32 && dy <= 32 && dy > 0;
            break;
        case STAGE_DATA_BAR_LEFT:
            collision = ay < 32 && -dx <= 32 && -dx >= 0;
            break;
        case STAGE_DATA_BAR_RIGHT:
            collision = ay < 32 && -dx <= 0 && -dx >= -32;
            break;
        default:
            continue;
        }
        const bool vertical = obstacle->type == STAGE_DATA_BAR_LEFT
            || obstacle->type == STAGE_DATA_BAR_RIGHT;
        if (collision && obstacle->frame == 0
            && (!vertical || !objects->vertical_bar_active)) {
            obstacle->frame++;
            if (vertical) {
                StageObjects_SetVerticalBarActive(true);
            }
            if (!vertical || orb->velocity_x == ORB_X_STILL) {
                Orb_ReflectY();
            } else {
                Orb_ReflectX();
            }
        }
        if (obstacle->frame != 0) {
            obstacle->frame = Math16_Wrap(obstacle->frame + 1);
            if (obstacle->frame >= 8) {
                obstacle->frame = 0;
                StageObjects_SetVerticalBarActive(false);
            }
            if (reset) {
                obstacle->frame = 0;
            }
        }
    }
}

bool Stage_BeginOrbComposite(
    const PTN *const sprites, const DRAW_TEXT_FONT *const font,
    const PELLET_ASSETS *const pellet_assets)
{
    ASSERT(!m_OrbComposite.active);
    if (Orb_AdvanceMotion()) {
        Stage_BreakCombo();
    }
    m_OrbComposite.boss = g_Session->stage_id % 5 == 4;
    m_OrbComposite.active = true;
    m_OrbComposite.waiting = false;
    return Stage_ResumeOrbComposite(sprites, font, pellet_assets);
}

bool Stage_ResumeOrbComposite(
    const PTN *const sprites, const DRAW_TEXT_FONT *const font,
    const PELLET_ASSETS *const pellet_assets)
{
    if (!m_OrbComposite.active) {
        return true;
    }
    if (m_OrbComposite.waiting) {
        if (!Wait_DelayReady(1)) {
            return false;
        }
        m_OrbComposite.waiting = false;
    } else if (!Wait_DelayReady(1)) {
        m_OrbComposite.waiting = true;
        return false;
    }
    Pellets_UpdateAndRender(pellet_assets, sprites);
    if (!m_OrbComposite.boss) {
        Stage_HitTestCards();
        Stage_UpdateObstacles(sprites, false);
    }
    if (!g_Orb->in_portal) {
        const ORB_PLAYER player = {
            .left = g_Player->left,
            .top = PLAYER_TOP,
            .invincible = g_Player->invincible,
            .invincible_against_orb = g_Player->invincible_against_orb,
        };
        if (Orb_PlayerHitTest(&player, ORB_REPEL_NONE)) {
            Player_Hit();
        }
        Orb_Erase(
            sprites, g_Orb->previous_left, g_Orb->previous_top, Orb_Image());
    }
    if (!m_OrbComposite.boss) {
        Stage_UpdateCards(sprites, font);
    }
    if (!g_Orb->in_portal && !g_Player->is_hit) {
        Orb_Put(sprites, g_Orb->left, g_Orb->top, Orb_Image());
    }
    Orb_KeepPosition();
    m_OrbComposite.active = false;
    return true;
}

void Stage_Init(void)
{
    memset(&m_Stage, 0, sizeof(m_Stage));
    m_Stage.first_stage = true;
    memset(&m_OrbComposite, 0, sizeof(m_OrbComposite));
}

void Stage_BeginRun(const uint32_t score, const uint8_t flip_cycle)
{
    m_Stage.score = score;
    m_Stage.flip_cycle = flip_cycle;
}

void Stage_Enter(const BOSS boss)
{
    m_Stage.boss = boss;
}

void Stage_Leave(void)
{
    m_Stage.frame = 0;
    m_Stage.boss = BOSS_NONE;
}

void Stage_Ready(void)
{
    m_Stage.maximum_combo = 0;
    m_Stage.frame = 0;
    m_Stage.combo = 0;
}

void Stage_StartFrames(void)
{
    m_Stage.timer_initialized = true;
    m_Stage.first_stage = false;
}

void Stage_EndLife(void)
{
    m_Stage.timer_initialized = false;
}

void Stage_AdvanceFrame(void)
{
    m_Stage.frame++;
}

void Stage_MarkFirstStage(void)
{
    m_Stage.first_stage = true;
}

void Stage_Clear(void)
{
    m_Stage.cleared = true;
}

void Stage_Advance(void)
{
    m_Stage.cleared = false;
    if (m_Stage.boss != BOSS_NONE) {
        m_Stage.first_stage = true;
    }
}

void Stage_FinishGame(void)
{
    m_Stage.game_cleared = true;
}

void Stage_BreakCombo(void)
{
    m_Stage.combo = 0;
}

void Stage_AddScore(const uint32_t points)
{
    m_Stage.score += points;
}
