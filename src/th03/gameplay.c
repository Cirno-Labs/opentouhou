#include "th03/gameplay.h"

#include "th03/audio.h"
#include "th03/background.h"
#include "th03/battle_result.h"
#include "th03/bomb.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/display/draw.h"
#include "th03/display/video.h"
#include "th03/effect_pool.h"
#include "th03/enemy_pool.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/hud.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/scene.h"
#include "th03/score.h"
#include "th03/shot_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    GAMEPLAY_UPDATE,
    GAMEPLAY_AFTER_PAUSE,
    GAMEPLAY_FLASH_POLL,
    GAMEPLAY_FLASH_DELAY,
    GAMEPLAY_FLASH_SHOW,
    GAMEPLAY_DRAW,
    GAMEPLAY_PRESENT,
    GAMEPLAY_PAUSE,
    GAMEPLAY_DONE,
} GAMEPLAY_PHASE;

typedef enum {
    DEFEAT_NONE,
    DEFEAT_EXPLOSION,
    DEFEAT_BANNER,
} DEFEAT;

typedef enum {
    M_RUNNING,
    M_QUIT,
    M_COMPLETE,
} M_RESULT;

typedef struct {
    bool sensed;
    bool paused;
} M_EVENTS;

typedef struct {
    GAMEPLAY counters;
    const GAMEPLAY_ASSETS *assets;
    const PI_IMAGE *enemy;
    INPUT_FRAME input;
    GAMEPLAY_PHASE phase;
    GAMEPLAY_PHASE pause_resume;
    M_RESULT result;
    DEFEAT defeat;
    uint16_t demo_frame;
    uint16_t safety[2];
    int16_t shift[2];
    uint8_t characters[2];
    uint8_t images[2];
    uint8_t speed;
    uint8_t bullet_speed;
    uint8_t cpu_damage;
    uint8_t reset_frames;
    uint8_t damage_all[2];
    uint8_t loser;
    uint8_t page_back;
    uint8_t page_front;
    bool quit_requested;
} M_GAMEPLAY;

static const uint16_t m_Safety[10][6] = {
    { 100, 50, 20, 0, 0, 0 },
    { 200, 100, 50, 20, 0, 0 },
    { 300, 200, 100, 50, 10, 0 },
    { 400, 300, 200, 100, 50, 10 },
    { 500, 400, 250, 150, 70, 20 },
    { 600, 500, 300, 200, 100, 50 },
    { 1000, 700, 500, 300, 200, 100 },
    { 1500, 800, 600, 300, 200, 100 },
    { 65530, 1500, 1000, 800, 700, 500 },
    { 65530, 2000, 1800, 1300, 1000, 700 },
};

static M_GAMEPLAY m_Gameplay;

const GAMEPLAY *const g_Gameplay = &m_Gameplay.counters;

static const uint16_t m_CpuSafety[4] = { 1000, 1900, 4000, 65535 };

static PLAYFIELD_FRAME M_Frame(void)
{
    return (PLAYFIELD_FRAME) {
        { m_Gameplay.shift[0], m_Gameplay.shift[1] },
        m_Gameplay.counters.result_frame,
        m_Gameplay.speed,
    };
}

static COMBAT_INPUT M_Combat(void)
{
    return (COMBAT_INPUT) {
        .frame = M_Frame(),
        .bullet_speed = m_Gameplay.bullet_speed,
        .bombs = { Bomb_IsActive(0), Bomb_IsActive(1) },
        .damage_all = {
            m_Gameplay.damage_all[0] != 0,
            m_Gameplay.damage_all[1] != 0,
        },
        .banner = m_Gameplay.defeat == DEFEAT_BANNER,
    };
}

static void M_Round(const bool retry)
{
    const uint8_t difficulty = g_Session->options.difficulty;
    uint8_t levels[2] = {
        Gauge_GetLevels().players[0],
        Gauge_GetLevels().players[1],
    };
    const int32_t bonus = difficulty == DIFFICULTY_HARD //
        ? 2
        : difficulty == DIFFICULTY_LUNATIC //
            ? 8
            : 0;
    uint8_t boss = difficulty == DIFFICULTY_EASY
        ? g_Session->stage / 2 + m_Gameplay.counters.round
        : g_Session->stage + m_Gameplay.counters.round * 2 + bonus;
    m_Gameplay.speed = difficulty == DIFFICULTY_LUNATIC
        ? 96
        : (m_Gameplay.counters.round << (difficulty == DIFFICULTY_EASY ? 4 : 5))
            + (difficulty == DIFFICULTY_HARD ? 32 : 0);
    if (m_Gameplay.speed > 127) {
        m_Gameplay.speed = 127;
    }
    m_Gameplay.bullet_speed = difficulty < DIFFICULTY_HARD //
        ? 0
        : difficulty == DIFFICULTY_HARD //
            ? 8
            : 24;
    if (boss > 16) {
        boss = 16;
    }
    for (uint8_t p = 0; p < 2; p++) {
        if (g_Session->mode != SESSION_STORY) {
            levels[p] += difficulty == DIFFICULTY_EASY //
                ? 1
                : difficulty == DIFFICULTY_LUNATIC //
                    ? 4
                    : 2;
        }
        if (levels[p] > 16) {
            levels[p] = 16;
        }
    }
    if (g_Session->mode == SESSION_STORY) {
        int16_t column = m_Gameplay.counters.round - g_Session->credits + 3;
        if (column > 5) {
            column = 5;
        }
        ASSERT(column >= 0 && g_Session->stage <= STAGE_ENDING);
        uint32_t safety = m_Safety[g_Session->stage][column];
        if (difficulty == DIFFICULTY_EASY) {
            safety /= 3;
        } else if (difficulty == DIFFICULTY_HARD) {
            safety *= 2;
        } else if (difficulty == DIFFICULTY_LUNATIC) {
            safety = safety * 3 + 500;
        }
        m_Gameplay.safety[1] = safety > 65535 ? 65535 : (uint16_t)safety;
    }
    m_Gameplay.counters.frame = m_Gameplay.counters.result_frame = 0;
    m_Gameplay.reset_frames = 1;
    m_Gameplay.defeat = DEFEAT_NONE;
    m_Gameplay.quit_requested = false;
    memset(m_Gameplay.damage_all, 0, sizeof(m_Gameplay.damage_all));
    memset(m_Gameplay.shift, 0, sizeof(m_Gameplay.shift));
    Random_Fill(RANDOM_FILL_BACKWARD);
    BulletPool_BeginRound();
    Combat_BeginRound();
    Extra_BeginRound();
    ShotPool_BeginRound();
    Charge_BeginRound();
    Boss_BeginRound();
    Player_BeginRound(m_Gameplay.safety);
    EnemyPool_BeginRound(retry);
    if (!retry) {
        levels[0] = levels[1] =
            g_Session->mode == SESSION_STORY ? g_Session->stage + 1 : 1;
        if (g_Session->demo != 0) {
            m_Gameplay.speed = 64;
            m_Gameplay.bullet_speed = 0;
            boss = 8;
            levels[0] = levels[1] = 9;
        }
    }
    Gauge_BeginRound(levels, boss);
    Hud_BeginRound(
        g_Session->mode,
        g_Session->mode == SESSION_STORY //
            ? g_Session->stage
            : m_Gameplay.counters.round);
    m_Gameplay.phase = GAMEPLAY_UPDATE;
}

static void M_Retry(void)
{
    const CLIP screen = { 0, 0, 639, 199 };
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Draw_BoxFill(&screen, 0, 0, 639, 199, 2);
    }
    Video_AccessPage(1);
    Video_ShowPage(0);
    Session_Reseed(m_Gameplay.counters.frame);
    m_Gameplay.counters.round++;
    M_Round(true);
    Background_ResetVelocity();
    Audio_ResetEffects();
    Hud_Wipe();
    Palette_Import(m_Gameplay.enemy->palette);
    Palette_Show();
    Hud_DrawStatic(
        m_Gameplay.assets->gaiji, g_Session, m_Gameplay.counters.wins);
    Palette_SetTone(100);
}

static INPUT_FRAME M_Input(const INPUT_FRAME raw)
{
    INPUT_FRAME result = raw;
    if (g_Session->demo != 0) {
        result.single |= result.players[0];
        result.players[0] = result.players[1] = 0;
    } else if (g_Session->cpu[0] && g_Session->cpu[1]) {
        if ((result.single & (GAME_KEY_CANCEL | GAME_KEY_OK)) != 0) {
            result.single = GAME_KEY_CANCEL;
        }
        result.players[0] = result.players[1] = 0;
    } else if (g_Session->cpu[1]) {
        result.players[0] |= result.single;
        result.players[1] = 0;
    } else if (g_Session->cpu[0]) {
        result.players[1] = result.single | result.players[0];
        result.players[0] = 0;
    }
    return result;
}

static void M_Update(const INPUT_FRAME *const input, M_EVENTS *const events)
{
    Collision_Clear();
    BulletPool_BeginUpdate();
    for (uint8_t p = 0; p < 2; p++) {
        const COMBAT_INPUT combat = M_Combat();
        const EXTRA_INPUT extra = {
            .frame = combat.frame,
            .bullet_speed = combat.bullet_speed,
            .bombs = { combat.bombs[0], combat.bombs[1] },
            .banner = combat.banner,
            .pattern = Gauge_GetExtraPattern(p),
        };
        Extra_Update(p, &extra);
        const BOSS_INPUT boss = {
            .combat = M_Combat(),
            .palette = m_Gameplay.enemy->palette,
            .frame = m_Gameplay.counters.frame,
        };
        Boss_Update(p, &boss);
        Bomb_Update(p, m_Gameplay.enemy->palette);
    }
    EffectPool_UpdateHits();
    ShotPool_Update();
    for (uint8_t p = 0; p < 2; p++) {
        Player_UpdateCharge(p, Boss_GetTarget(p));
    }
    Hud_UpdateIntro();
    EnemyPool_UpdateFormations(m_Gameplay.speed, Hud_IsIntroActive());
    const BULLET_INPUT bullets = {
        .frame = M_Frame(),
        .base_speed = m_Gameplay.bullet_speed,
        .bombs = { Bomb_IsActive(0), Bomb_IsActive(1) },
        .damage_all = {
            m_Gameplay.damage_all[0] != 0,
            m_Gameplay.damage_all[1] != 0,
        },
        .blocks_transfer = { Gauge_BlocksTransfer(0), Gauge_BlocksTransfer(1) },
        .check_pellet = Combat_CheckPellet,
    };
    BulletPool_Update(&bullets);
    const MATH16_VECTOR centers[2] = {
        Player_GetCenter(0),
        Player_GetCenter(1),
    };
    EnemyPool_UpdateScripts(centers);
    const COMBAT_INPUT combat = M_Combat();
    Combat_HitEnemies(&combat);
    Combat_UpdateFireballs(combat.bombs);
    for (uint8_t p = 0; p < 2; p++) {
        const PLAYFIELD_FRAME frame = M_Frame();
        Gauge_Update(
            p, &frame, m_Gameplay.bullet_speed, m_Gameplay.enemy->palette);
    }
    EffectPool_UpdateBursts();
    m_Gameplay.input = M_Input(*input);
    events->sensed = true;
    for (uint8_t p = 0; p < 2; p++) {
        if (m_Gameplay.damage_all[p] != 0) {
            m_Gameplay.damage_all[p]--;
        }
        const PLAYER_INPUT player = {
            .boss_target = Boss_GetTarget(p),
            .frame = m_Gameplay.counters.frame,
            .result_frame = m_Gameplay.counters.result_frame,
            .palette_tone = g_Palette->tone,
            .foreground_shift = m_Gameplay.shift[p],
            .banner = m_Gameplay.defeat == DEFEAT_BANNER,
        };
        const PLAYER_ACTION action =
            Player_Update(p, m_Gameplay.input.players[p], &player);
        if (action.damage_all) {
            m_Gameplay.damage_all[p] = 1;
        }
        if (action.spent_bomb) {
            Hud_DrawBombs(m_Gameplay.assets->gaiji, p);
        }
        if (m_Gameplay.defeat != DEFEAT_BANNER) {
            const PLAYER_HIT hit = Player_CheckHit(
                p, m_Gameplay.cpu_damage, g_Palette->tone, m_Gameplay.shift[p],
                action.suppress_collision || m_Gameplay.defeat != DEFEAT_NONE);
            if (hit.hit) {
                Hud_DrawHearts(m_Gameplay.assets->gaiji, p);
            }
            if (hit.defeated) {
                m_Gameplay.loser = p;
            } else {
                const PLAYER_LOSS loss = Player_UpdateLoss(
                    p, m_Gameplay.shift[p], m_Gameplay.counters.result_frame);
                if (loss.active) {
                    m_Gameplay.reset_frames = 2;
                    m_Gameplay.shift[p] = loss.foreground_shift;
                    Palette_SetTone(loss.palette_tone);
                    if (loss.started) {
                        m_Gameplay.defeat = DEFEAT_EXPLOSION;
                        m_Gameplay.damage_all[p ^ 1] = 1;
                        Audio_PlayEffect(AUDIO_EFFECT_DEFEAT);
                    }
                    if (loss.finished) {
                        m_Gameplay.defeat = DEFEAT_BANNER;
                        const uint8_t winner = p ^ 1;
                        m_Gameplay.counters.wins[winner]++;
                        Session_SetWinner(winner);
                        m_Gameplay.counters.result_frame = 0;
                        Hud_DrawWins(
                            m_Gameplay.assets->gaiji, winner,
                            m_Gameplay.counters.wins[winner]);
                    }
                }
            }
        }
    }
    Audio_UpdateEffects();
}

static void M_Exit(const M_RESULT result)
{
    Session_Reseed(m_Gameplay.counters.frame);
    m_Gameplay.result = result;
    m_Gameplay.phase = GAMEPLAY_DONE;
}

static bool M_Draw(void)
{
    const GAMEPLAY_ASSETS *const assets = m_Gameplay.assets;
    for (uint8_t p = 0; p < 2; p++) {
        const uint8_t image = m_Gameplay.images[p];
        const BOMB_IMAGES bomb = {
            &assets->shots[image][0],
            &assets->shots[image][1],
            &assets->bombs[image],
        };
        Bomb_Draw(p, &bomb, m_Gameplay.shift);
    }
    for (uint8_t p = 0; p < 2; p++) {
        const BOSS_INPUT boss = {
            .combat = M_Combat(),
            .palette = m_Gameplay.enemy->palette,
            .frame = m_Gameplay.counters.frame,
        };
        Boss_Draw(
            p, &assets->shots[m_Gameplay.images[p]][1], &assets->frame, &boss);
    }
    const PI_IMAGE *const normal[2] = {
        &assets->shots[m_Gameplay.images[0]][0],
        &assets->shots[m_Gameplay.images[1]][0],
    };
    ShotPool_Draw(normal, m_Gameplay.shift);
    EnemyPool_Draw(m_Gameplay.enemy, m_Gameplay.shift);
    const COMBAT_INPUT combat = M_Combat();
    Combat_HitFireballs(&combat);
    Combat_DrawFireballs(m_Gameplay.enemy, &assets->frame, m_Gameplay.shift);
    EffectPool_DrawHits(&assets->frame, m_Gameplay.counters.result_frame);
    for (uint8_t p = 0; p < 2; p++) {
        const PI_IMAGE *const extra = &assets->shots[m_Gameplay.images[p]][1];
        Extra_Draw(p, normal[p], extra, &assets->frame, m_Gameplay.shift);
        Charge_Draw(
            p, normal[p], extra, m_Gameplay.counters.result_frame,
            m_Gameplay.shift[p]);
    }
    const BFNT *const players[2] = {
        &assets->players[m_Gameplay.images[0]],
        &assets->players[m_Gameplay.images[1]],
    };
    Player_Draw(
        players, &assets->rings, m_Gameplay.enemy, m_Gameplay.shift,
        m_Gameplay.counters.result_frame, m_Gameplay.page_back != 0);
    EffectPool_DrawBursts();
    const BULLET_IMAGES bullets = {
        .normal = { normal[0], normal[1] },
        .extra = {
            &assets->shots[m_Gameplay.images[0]][1],
            &assets->shots[m_Gameplay.images[1]][1],
        },
        .frame = &assets->frame,
    };
    BulletPool_Draw(&bullets, m_Gameplay.shift);
    if (m_Gameplay.defeat == DEFEAT_BANNER) {
        Hud_DrawDefeat(
            &assets->loss, m_Gameplay.loser, m_Gameplay.counters.result_frame);
        const bool story = g_Session->mode == SESSION_STORY;
        const bool match = story //
            ? g_Session->winner == 0
            : m_Gameplay.counters.wins[0] >= 2
                || m_Gameplay.counters.wins[1] >= 2;
        if (match) {
            BattleResult_Draw(
                assets->results, assets->gaiji, g_Session, m_Gameplay.loser ^ 1,
                m_Gameplay.counters.result_frame);
        }
        const uint16_t finish =
            match ? (g_Session->stage < STAGE_9 ? 320 : 460) : 160;
        if (m_Gameplay.counters.result_frame == finish) {
            Hud_BeginCover();
        } else if (Hud_IsCovered()) {
            if (match || (story && g_Session->lives == 0)) {
                Score_Commit(match ? g_Session->winner : 0);
                M_Exit(M_COMPLETE);
            } else {
                if (story) {
                    Session_LoseLife();
                }
                M_Retry();
            }
            return false;
        }
    }
    Hud_DrawGauges(m_Gameplay.enemy, m_Gameplay.counters.result_frame);
    if (Score_Draw(assets->gaiji)) {
        Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
    }
    const SPRITE_BANK *const portraits[2] = {
        &assets->portraits[m_Gameplay.images[0]],
        &assets->portraits[m_Gameplay.images[1]],
    };
    Hud_DrawWarnings(portraits);
    Hud_DrawIntro(&assets->round);
    Score_DrawCombos(assets->gaiji, m_Gameplay.counters.result_frame);
    Hud_UpdateTransition();
    if (g_Session->demo != 0) {
        if (m_Gameplay.demo_frame < 7000) {
            m_Gameplay.demo_frame++;
        } else if (m_Gameplay.demo_frame == 7000) {
            Hud_BeginCover();
        }
        if (Hud_IsCovered() || m_Gameplay.input.single != 0) {
            m_Gameplay.quit_requested = true;
        }
    }
    return true;
}

static void M_Advance(void)
{
    m_Gameplay.counters.frame++;
    m_Gameplay.counters.result_frame++;
    if (m_Gameplay.counters.result_frame % 64 == 0) {
        if (m_Gameplay.speed < 127) {
            m_Gameplay.speed++;
        }
        if (m_Gameplay.counters.result_frame % 1024 == 0) {
            Random_Fill(RANDOM_FILL_BACKWARD);
            Player_AdvanceDamage();
        }
        if (m_Gameplay.counters.result_frame < 2000) {
            Player_ResetControlFrames();
        }
    }
    m_Gameplay.phase = GAMEPLAY_UPDATE;
}

static void M_Pause(const GAMEPLAY_PHASE resume, M_EVENTS *const events)
{
    m_Gameplay.pause_resume = resume;
    m_Gameplay.phase = GAMEPLAY_PAUSE;
    events->paused = true;
}

RESULT Gameplay_Begin(
    const GAMEPLAY_ASSETS *const assets, const PI_IMAGE *const enemy)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.assets = assets;
    m_Gameplay.enemy = enemy;
    for (uint8_t p = 0; p < 2; p++) {
        const int32_t character = Session_GetCharacter(g_Session->paletted[p]);
        FAIL_IF(character < 0, "Invalid battle character");
        m_Gameplay.characters[p] = (uint8_t)character;
        m_Gameplay.images[p] = g_Session->paletted[p] - 1;
    }
    MUST(EnemyPool_Begin(&assets->formations));
    Random_Reset();
    Random_Seed(g_Session->seed);
    Collision_Init();
    Player_Init(m_Gameplay.characters);
    ShotPool_Init();
    Charge_Init(m_Gameplay.characters);
    BulletPool_Init();
    Combat_Init();
    Extra_Init(m_Gameplay.characters);
    Gauge_Init(m_Gameplay.characters);
    Boss_Init(m_Gameplay.characters);
    Bomb_Init(m_Gameplay.characters);
    EffectPool_Init();
    Hud_Init();
    BattleResult_Init();
    if (g_Session->mode != SESSION_STORY) {
        m_Gameplay.safety[0] = m_Gameplay.safety[1] =
            g_Session->cpu[0] && g_Session->cpu[1]
            ? 65535
            : m_CpuSafety[g_Session->options.difficulty];
    }
    m_Gameplay.cpu_damage =
        g_Session->mode == SESSION_STORY && g_Session->stage < STAGE_7
        ? 3 - g_Session->stage / 2
        : 0;
    M_Round(false);
    Score_Begin();
    Background_Begin(m_Gameplay.characters[1]);
    Wait_BeginProgram();
    Video_CopyPage(0);
    Video_SetMode(VIDEO_200_LINES);
    Video_AccessPage(1);
    Video_ShowPage(0);
    m_Gameplay.page_front = 1;
    Palette_Import(enemy->palette);
    Palette_SetTone(100);
    Audio_ResetEffects();
    Hud_Wipe();
    Hud_DrawStatic(assets->gaiji, g_Session, m_Gameplay.counters.wins);
    Audio_StartSong();
    return OK;
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    while (true) {
        switch (m_Gameplay.phase) {
        case GAMEPLAY_UPDATE:
            if (m_Gameplay.quit_requested) {
                M_Exit(M_QUIT);
                break;
            }
            M_Update(input, &events);
            m_Gameplay.phase = GAMEPLAY_AFTER_PAUSE;
            if ((m_Gameplay.input.single & GAME_KEY_CANCEL) != 0) {
                M_Pause(GAMEPLAY_AFTER_PAUSE, &events);
            }
            break;
        case GAMEPLAY_AFTER_PAUSE:
            if (Hud_BeginWarningFlash(m_Gameplay.assets->gaiji)) {
                m_Gameplay.phase = GAMEPLAY_FLASH_POLL;
            } else {
                m_Gameplay.phase = GAMEPLAY_DRAW;
            }
            break;
        case GAMEPLAY_FLASH_POLL:
            m_Gameplay.input = *input;
            events.sensed = true;
            m_Gameplay.phase = GAMEPLAY_FLASH_DELAY;
            if ((input->single & GAME_KEY_CANCEL) != 0) {
                M_Pause(GAMEPLAY_FLASH_DELAY, &events);
            }
            break;
        case GAMEPLAY_FLASH_DELAY:
            Wait_ResetFrame();
            m_Gameplay.phase = GAMEPLAY_FLASH_SHOW;
            break;
        case GAMEPLAY_FLASH_SHOW:
            if (Wait_Frames() == 0) {
                goto waiting;
            }
            m_Gameplay.phase =
                Hud_UpdateWarningFlash() ? GAMEPLAY_FLASH_POLL : GAMEPLAY_DRAW;
            break;
        case GAMEPLAY_DRAW:
            for (uint8_t p = 0; p < 2; p++) {
                Hud_UpdateWarning(
                    p, m_Gameplay.assets->gaiji, m_Gameplay.enemy->palette);
            }
            Background_Update(
                m_Gameplay.counters.frame, m_Gameplay.counters.result_frame);
            Background_Draw(m_Gameplay.enemy);
            if (M_Draw()) {
                m_Gameplay.phase = GAMEPLAY_PRESENT;
            }
            break;
        case GAMEPLAY_PRESENT:
            if (Wait_Frames() < m_Gameplay.reset_frames) {
                goto waiting;
            }
            Wait_ResetFrame();
            m_Gameplay.reset_frames = 1;
            Palette_Show();
            Video_ShowPage(m_Gameplay.page_front);
            Video_AccessPage(m_Gameplay.page_back);
            m_Gameplay.page_front = m_Gameplay.page_back;
            m_Gameplay.page_back ^= 1;
            {
                const CLIP screen = { 0, 0, 639, 199 };
                Draw_BoxFill(&screen, 16, 8, 303, 191, 0);
                Draw_BoxFill(&screen, 336, 8, 623, 191, 1);
            }
            M_Advance();
            break;
        case GAMEPLAY_PAUSE:
        case GAMEPLAY_DONE:
            goto waiting;
        }
    }
waiting:
    return events;
}

void Gameplay_Update(void)
{
    const M_EVENTS events = M_Step(g_Input);
    if (m_Gameplay.result == M_COMPLETE) {
        Scene_Notify(SCENE_EVENT_BATTLE_END);
        return;
    }
    if (m_Gameplay.result == M_QUIT) {
        // A demo quits on its end or a key; a battle only from the pause.
        Scene_Notify(
            g_Session->demo != 0 ? SCENE_EVENT_DONE : SCENE_EVENT_ABORT_GAME);
        return;
    }
    if (events.sensed) {
        Input_Keep(&m_Gameplay.input, false);
    }
    if (events.paused) {
        Scene_Notify(SCENE_EVENT_PAUSE);
    }
}

void Gameplay_Resume(const bool quit, const INPUT_FRAME *const input)
{
    m_Gameplay.input = *input;
    m_Gameplay.quit_requested |= quit;
    m_Gameplay.phase = m_Gameplay.pause_resume;
}

void Gameplay_End(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}
