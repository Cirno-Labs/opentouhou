#include "th01/bosses/defeat.h"

#include "th01/audio.h"
#include "th01/bomb.h"
#include "th01/bosses/boss.h"
#include "th01/display/palette.h"
#include "th01/hud.h"
#include "th01/hud_hp.h"
#include "th01/player.h"
#include "th01/player/shots.h"
#include "th01/session.h"
#include "th01/stage.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

static void M_Whiteout(void)
{
    PALETTE saved = g_Palette->saved;
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            int8_t *const value = &saved.colors[color][component];
            if (*value < 15) {
                (*value)++;
            }
        }
    }
    Palette_Set(&saved);
}

static bool M_Whitein(const PALETTE *const post_defeat)
{
    int32_t done = 0;
    PALETTE saved = g_Palette->saved;
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            int8_t *const value = &saved.colors[color][component];
            const int8_t target = post_defeat->colors[color][component];
            ASSERT(target >= 0 && target <= 15);
            if (*value > target) {
                (*value)--;
            } else {
                done++;
            }
        }
    }
    Palette_Set(&saved);
    return done == 48;
}

static void M_Restore(BOSS_DEFEAT *const defeat, const PTN *const miko)
{
    defeat->frame = 0;
    Palette_SetGray(15);
    Video_SelectDrawingPage(1);
    Video_CopyRect(1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
    Video_SelectDrawingPage(0);
    Sprite_PtnPut(miko, 0, -1, g_Player->left, PLAYER_TOP);
    defeat->phase = BOSS_DEFEAT_WHITEIN;
}

RESULT BossDefeat_ValidateSprites(const PTN *const miko)
{
    FAIL_IF(
        miko->count < 1 || miko->pixels == nullptr,
        "Missing default player sprite");
    return OK;
}

void BossDefeat_Begin(BOSS_DEFEAT *const defeat, const BOSS_DEFEAT_KIND kind)
{
    ASSERT(defeat->phase == BOSS_DEFEAT_DONE);
    ASSERT(kind == BOSS_DEFEAT_REGULAR || kind == BOSS_DEFEAT_SINGYOKU);
    *defeat = (BOSS_DEFEAT) { .phase = BOSS_DEFEAT_SCROLL_WAIT, .kind = kind };
    Wait_BeginEdge(&defeat->wait);
}

bool BossDefeat_Resume(
    BOSS_DEFEAT *const defeat, const PALETTE *const post_defeat,
    const PTN *const miko, const int16_t *const origin_top)
{
    while (true) {
        switch (defeat->phase) {
        case BOSS_DEFEAT_DONE:
            return true;
        case BOSS_DEFEAT_SCROLL_WAIT:
            if (!Wait_EdgeReady(&defeat->wait)) {
                return false;
            }
            Video_SetScroll(0);
            defeat->top = Math16_Wrap(
                *origin_top + (defeat->kind == BOSS_DEFEAT_SINGYOKU ? 48 : 16));
            ASSERT(defeat->top >= 0 && defeat->top < VIDEO_HEIGHT);
            defeat->bottom = defeat->top;
            defeat->phase = BOSS_DEFEAT_WHITEOUT;
            break;
        case BOSS_DEFEAT_WHITEOUT: {
            if (defeat->top >= 0) {
                Video_HorizontalLine(0, VIDEO_WIDTH - 1, defeat->top, 7);
            }
            if (defeat->bottom < VIDEO_HEIGHT) {
                Video_HorizontalLine(0, VIDEO_WIDTH - 1, defeat->bottom, 7);
            }
            const int16_t distance =
                defeat->kind == BOSS_DEFEAT_SINGYOKU ? 1 : 2;
            defeat->top -= distance;
            defeat->bottom += distance;
            defeat->frame++;
            if (defeat->top < 0 && defeat->bottom >= VIDEO_HEIGHT) {
                M_Restore(defeat, miko);
                break;
            }
            if (defeat->frame % (defeat->kind == BOSS_DEFEAT_SINGYOKU ? 15 : 7)
                == 0) {
                M_Whiteout();
            }
            defeat->phase = BOSS_DEFEAT_WHITEOUT_DELAY;
            break;
        }
        case BOSS_DEFEAT_WHITEOUT_DELAY:
            if (!Wait_DelayReady(1)) {
                return false;
            }
            defeat->phase = BOSS_DEFEAT_WHITEOUT;
            break;
        case BOSS_DEFEAT_WHITEIN:
            defeat->frame++;
            if (defeat->frame % (defeat->kind == BOSS_DEFEAT_SINGYOKU ? 15 : 5)
                    == 0
                && M_Whitein(post_defeat)) {
                if (defeat->kind == BOSS_DEFEAT_REGULAR) {
                    Stage_Clear();
                    Player_Hit();
                }
                defeat->phase = BOSS_DEFEAT_DONE;
                return true;
            }
            defeat->phase = BOSS_DEFEAT_WHITEIN_DELAY;
            break;
        case BOSS_DEFEAT_WHITEIN_DELAY:
            if (!Wait_DelayReady(1)) {
                return false;
            }
            defeat->phase = BOSS_DEFEAT_WHITEIN;
            break;
        }
    }
}

static void M_Flash(const uint8_t *const colors, const uint8_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        ASSERT(colors[i] < 16);
        Palette_SetColor(colors[i], 15, 15, 15);
    }
}

void BossHit_UpdateAndRender(
    BOSS_HIT *const hit, int16_t *const hp, const PALETTE *const boss_palette,
    const uint8_t *const flash_colors, const uint8_t flash_count,
    const int16_t hit_score, const bool orb_hit, const BOSS_SHOT_HITBOX box)
{
    Shots_HitTestBoss(
        box.left, box.top, box.width_minus_shot, box.height_minus_shot);
    if ((orb_hit && !hit->invincible)
        || Bomb_DealsDamage(g_Session->lives, g_Session->frame_rand)) {
        hit->frame = 0;
        M_Flash(flash_colors, flash_count);
        *hp = Math16_Wrap(*hp - 1);
        hit->invincible = true;
        const ORB *const orb = g_Orb;
        if (orb->velocity_x == ORB_X_LEFT_4
            || orb->velocity_x == ORB_X_LEFT_8) {
            Orb_SetVelocityX(ORB_X_RIGHT_4);
        } else if (
            orb->velocity_x == ORB_X_RIGHT_4
            || orb->velocity_x == ORB_X_RIGHT_8) {
            Orb_SetVelocityX(ORB_X_LEFT_4);
        } else if (orb->velocity_x == ORB_X_STILL) {
            Orb_SetVelocityX(orb->left < 304 ? ORB_X_RIGHT_4 : ORB_X_LEFT_4);
        }
        Stage_AddScore((uint32_t)(int32_t)hit_score);
        Hud_ScoreAndCombo(g_Stage->score, g_Stage->combo);
        Audio_PlayEffect(SOUND_EFFECT_BOSS_HIT);
        HudHp_Decrement(*hp);
    }
    if (hit->invincible && hit->frame < 40) {
        if (hit->frame % 4 == 2) {
            M_Flash(flash_colors, flash_count);
        } else if (hit->frame % 4 == 0) {
            Palette_Set(boss_palette);
        }
    } else if (hit->frame > 40) {
        Palette_Set(boss_palette);
        hit->frame = 0;
        hit->invincible = false;
    }
}
