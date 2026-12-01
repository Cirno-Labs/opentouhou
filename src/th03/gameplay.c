#include "th03/gameplay.h"

#include "th03/audio.h"
#include "th03/background.h"
#include "th03/bomb.h"
#include "th03/bosses/boss.h"
#include "th03/bullets.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/cpu.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/enemies.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/hud.h"
#include "th03/player.h"
#include "th03/score.h"
#include "th03/screens/pause.h"
#include "th03/screens/results.h"
#include "th03/shots.h"
#include "th03/target.h"

#include "core/base/assert.h"
#include "core/hash/crc32.h"

#include <stdio.h>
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

typedef struct {
    SESSION *session;
    const STAGE_INTRO_ASSETS *pictures;
    const GAMEPLAY_ASSETS *assets;
    const PI_IMAGE *enemy;
    WAIT_CLOCK *clock;
    RANDOM random;
    INPUT_FRAME input;
    GAMEPLAY_PHASE phase;
    GAMEPLAY_PHASE pause_resume;
    GAMEPLAY_RESULT result;
    DEFEAT defeat;
    uint32_t frame;
    uint16_t result_frame;
    uint16_t demo_frame;
    uint16_t safety[2];
    uint64_t pause_edge;
    int16_t shift[2];
    uint8_t characters[2];
    uint8_t images[2];
    uint8_t wins[2];
    uint8_t round;
    uint8_t speed;
    uint8_t bullet_speed;
    uint8_t cpu_damage;
    uint8_t reset_frames;
    uint8_t damage_all[2];
    uint8_t loser;
    uint8_t page_back;
    uint8_t page_front;
    bool quit_requested;
    bool pause_cpu;
} GAMEPLAY;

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

static GAMEPLAY m_Gameplay;

static const uint16_t m_CpuSafety[4] = { 1000, 1900, 4000, 65535 };

static const char *const m_ResultLabels[9] = {
    "ＭＡＸ　Ｃｏｍｂｏ　　　×",        "ゲージアタック回数　　　×",
    "ボスアタック回数　　　　×",        "ボスリバーサル回数　　　×",
    "ボスパニック回数　　　　×",        "　　　ＴＯＴＡＬ　　　　　",
    "　　ＷＩＮＮＥＲ　ＢＯＮＵＳ　　", "　　　ＡＬＬ　ＣＬＥＡＲ！！　　",
    "残り人数　　　　　　　　×",
};

static RESULT M_Bank(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, const int32_t count,
    const uint8_t bits, BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count != count
            || out->bits_per_pixel != bits,
        "Invalid battle pattern geometry: %s", path);
    return OK;
}

static RESULT M_Portrait(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadMrs(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

RESULT Gameplay_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (uint8_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02uCH.BF2", i);
        MUST(M_Bank(files, path, allocator, 32, 32, 9, 4, &out->players[i]));
        snprintf(path, sizeof(path), "%02uBM.MRS", i);
        MUST(M_Portrait(files, path, allocator, &out->bombs[i]));
        snprintf(path, sizeof(path), "%02uEX.MRS", i);
        MUST(M_Portrait(files, path, allocator, &out->portraits[i]));
    }
    MUST(M_Bank(files, "LOSE.BF2", allocator, 64, 32, 4, 4, &out->loss));
    MUST(M_Bank(files, "ROUND.BF2", allocator, 32, 16, 22, 4, &out->round));
    MUST(M_Bank(files, "ZIKICW.BF2", allocator, 32, 16, 16, 4, &out->rings));
    BFNT gaiji;
    MUST(M_Bank(files, "GAMEFT.BFT", allocator, 16, 16, 256, 1, &gaiji));
    MUST(Fonts_LoadGaiji(&gaiji, out->gaiji));
    for (uint8_t i = 0; i < 9; i++) {
        MUST(Fonts_LoadText(
            font, m_ResultLabels[i], allocator, &out->results[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "ENEDAT.DAT", VFS_STREAM, &reader));
    const RESULT result =
        Scripts_LoadFormations(&reader, allocator, &out->formations);
    Reader_Close(&reader);
    return result;
}

static PLAYFIELD_FRAME M_Frame(void)
{
    return (PLAYFIELD_FRAME) { { m_Gameplay.shift[0], m_Gameplay.shift[1] },
                               m_Gameplay.result_frame,
                               m_Gameplay.speed };
}

static COMBAT_INPUT M_Combat(void)
{
    return (COMBAT_INPUT) {
        .frame = M_Frame(),
        .bullet_speed = m_Gameplay.bullet_speed,
        .bombs = { Bomb_IsActive(0), Bomb_IsActive(1) },
        .damage_all = { m_Gameplay.damage_all[0] != 0,
                        m_Gameplay.damage_all[1] != 0 },
        .banner = m_Gameplay.defeat == DEFEAT_BANNER,
    };
}

static void M_Round(const bool retry)
{
    SESSION *const session = m_Gameplay.session;
    const uint8_t rank = session->options.rank;
    uint8_t levels[2] = { Gauge_GetLevels().players[0],
                          Gauge_GetLevels().players[1] };
    uint8_t boss = rank == 0 ? session->stage / 2 + m_Gameplay.round
                             : session->stage + m_Gameplay.round * 2
            + (rank == 2       ? 2
                   : rank == 3 ? 8
                               : 0);
    m_Gameplay.speed = rank == 3
        ? 96
        : (m_Gameplay.round << (rank == 0 ? 4 : 5)) + (rank == 2 ? 32 : 0);
    if (m_Gameplay.speed > 127) {
        m_Gameplay.speed = 127;
    }
    m_Gameplay.bullet_speed = rank < 2 ? 0 : rank == 2 ? 8 : 24;
    if (boss > 16) {
        boss = 16;
    }
    for (uint8_t p = 0; p < 2; p++) {
        if (session->mode != SESSION_STORY) {
            levels[p] += rank == 0 ? 1 : rank == 3 ? 4 : 2;
        }
        if (levels[p] > 16) {
            levels[p] = 16;
        }
    }
    if (session->mode == SESSION_STORY) {
        int16_t column = m_Gameplay.round - session->credits + 3;
        if (column > 5) {
            column = 5;
        }
        ASSERT(column >= 0 && session->stage < 10);
        uint32_t safety = m_Safety[session->stage][column];
        if (rank == 0) {
            safety /= 3;
        } else if (rank == 2) {
            safety *= 2;
        } else if (rank == 3) {
            safety = safety * 3 + 500;
        }
        m_Gameplay.safety[1] = safety > 65535 ? 65535 : (uint16_t)safety;
    }
    m_Gameplay.frame = m_Gameplay.result_frame = 0;
    m_Gameplay.reset_frames = 1;
    m_Gameplay.defeat = DEFEAT_NONE;
    m_Gameplay.quit_requested = false;
    memset(m_Gameplay.damage_all, 0, sizeof(m_Gameplay.damage_all));
    memset(m_Gameplay.shift, 0, sizeof(m_Gameplay.shift));
    Random_Fill(&m_Gameplay.random);
    Bullets_BeginRound();
    Combat_BeginRound();
    Extra_BeginRound();
    Shots_BeginRound();
    Charge_BeginRound();
    Boss_BeginRound();
    Player_BeginRound(&m_Gameplay.random);
    Enemies_BeginRound(&m_Gameplay.random, retry);
    Cpu_BeginRound(m_Gameplay.safety);
    if (!retry) {
        levels[0] = levels[1] =
            session->mode == SESSION_STORY ? session->stage + 1 : 1;
        if (session->demo != 0) {
            m_Gameplay.speed = 64;
            m_Gameplay.bullet_speed = 0;
            boss = 8;
            levels[0] = levels[1] = 9;
        }
    }
    Gauge_BeginRound(levels, boss);
    Hud_BeginRound(
        session->mode,
        session->mode == SESSION_STORY ? session->stage : m_Gameplay.round);
    m_Gameplay.phase = GAMEPLAY_UPDATE;
}

static void M_Retry(void)
{
    const CLIP screen = { 0, 0, 639, 199 };
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Draw_BoxFill(&screen, 0, 0, 639, 199, 2);
    }
    Video_AccessPage(0);
    Video_ShowPage(1);
    m_Gameplay.session->seed = m_Gameplay.frame;
    m_Gameplay.round++;
    M_Round(true);
    Background_ResetVelocity();
    Audio_ResetEffects();
    Hud_Wipe();
    Palette_Import(m_Gameplay.enemy->palette);
    Palette_Show();
    Hud_DrawStatic(
        m_Gameplay.assets->gaiji, m_Gameplay.session, m_Gameplay.wins);
    Palette_SetTone(100);
}

static INPUT_FRAME M_Input(const INPUT_FRAME raw)
{
    INPUT_FRAME result = raw;
    const SESSION *const session = m_Gameplay.session;
    if (session->demo != 0) {
        result.single |= result.players[0];
        result.players[0] = result.players[1] = 0;
    } else if (session->cpu[0] && session->cpu[1]) {
        if ((result.single & (GAME_KEY_CANCEL | GAME_KEY_OK)) != 0) {
            result.single = GAME_KEY_CANCEL;
        }
        result.players[0] = result.players[1] = 0;
    } else if (session->cpu[1]) {
        result.players[0] |= result.single;
        result.players[1] = 0;
    } else if (session->cpu[0]) {
        result.players[1] = result.single | result.players[0];
        result.players[0] = 0;
    }
    return result;
}

static void M_Update(
    const INPUT_FRAME *const input, GAMEPLAY_EVENTS *const events)
{
    Collision_Clear();
    Bullets_BeginUpdate();
    for (uint8_t p = 0; p < 2; p++) {
        const COMBAT_INPUT combat = M_Combat();
        const EXTRA_INPUT extra = { .frame = combat.frame,
                                    .bullet_speed = combat.bullet_speed,
                                    .bombs = { combat.bombs[0],
                                               combat.bombs[1] },
                                    .banner = combat.banner,
                                    .pattern = Gauge_GetExtraPattern(p) };
        Extra_Update(p, &m_Gameplay.random, &extra);
        const BOSS_INPUT boss = { .combat = M_Combat(),
                                  .palette = m_Gameplay.enemy->palette,
                                  .frame = m_Gameplay.frame };
        Boss_Update(p, &m_Gameplay.random, &boss);
        Bomb_Update(p, &m_Gameplay.random, m_Gameplay.enemy->palette);
    }
    Effects_UpdateHits();
    Shots_Update();
    for (uint8_t p = 0; p < 2; p++) {
        Player_UpdateCharge(p, Boss_GetTarget(p));
    }
    Hud_UpdateIntro(&m_Gameplay.random);
    Enemies_UpdateFormations(m_Gameplay.speed, Hud_IsIntroActive());
    const BULLET_INPUT bullets = {
        .frame = M_Frame(),
        .base_speed = m_Gameplay.bullet_speed,
        .bombs = { Bomb_IsActive(0), Bomb_IsActive(1) },
        .damage_all = { m_Gameplay.damage_all[0] != 0,
                        m_Gameplay.damage_all[1] != 0 },
        .blocks_transfer = { Gauge_BlocksTransfer(0), Gauge_BlocksTransfer(1) },
    };
    Bullets_Update(&m_Gameplay.random, &bullets);
    const MATH16_VECTOR centers[2] = { Player_GetCenter(0),
                                       Player_GetCenter(1) };
    Enemies_UpdateScripts(centers);
    const COMBAT_INPUT combat = M_Combat();
    Combat_HitEnemies(&m_Gameplay.random, &combat);
    Combat_UpdateFireballs(combat.bombs);
    for (uint8_t p = 0; p < 2; p++) {
        const PLAYFIELD_FRAME frame = M_Frame();
        Gauge_Update(
            p, &m_Gameplay.random, &frame, m_Gameplay.bullet_speed,
            m_Gameplay.enemy->palette);
    }
    Effects_UpdateBursts();
    m_Gameplay.input = M_Input(*input);
    events->sensed = true;
    for (uint8_t p = 0; p < 2; p++) {
        if (m_Gameplay.damage_all[p] != 0) {
            m_Gameplay.damage_all[p]--;
        }
        const PLAYER_INPUT player = {
            .boss_target = Boss_GetTarget(p),
            .frame = m_Gameplay.frame,
            .result_frame = m_Gameplay.result_frame,
            .palette_tone = g_Palette->tone,
            .foreground_shift = m_Gameplay.shift[p],
            .banner = m_Gameplay.defeat == DEFEAT_BANNER,
        };
        const PLAYER_ACTION action = Player_Update(
            p, m_Gameplay.input.players[p], &m_Gameplay.random,
            m_Gameplay.session, &player);
        if (action.damage_all) {
            m_Gameplay.damage_all[p] = 1;
        }
        if (action.spent_bomb) {
            Hud_DrawBombs(m_Gameplay.assets->gaiji, p);
        }
        if (m_Gameplay.defeat != DEFEAT_BANNER) {
            const PLAYER_HIT hit = Player_CheckHit(
                p, m_Gameplay.session, m_Gameplay.cpu_damage, g_Palette->tone,
                m_Gameplay.shift[p],
                action.suppress_collision || m_Gameplay.defeat != DEFEAT_NONE);
            if (hit.hit) {
                Hud_DrawHearts(m_Gameplay.assets->gaiji, p);
            }
            if (hit.defeated) {
                m_Gameplay.loser = p;
            } else {
                const PLAYER_LOSS loss = Player_UpdateLoss(
                    p, m_Gameplay.shift[p], m_Gameplay.result_frame);
                if (loss.active) {
                    m_Gameplay.reset_frames = 2;
                    m_Gameplay.shift[p] = loss.foreground_shift;
                    Palette_SetTone(loss.palette_tone);
                    if (loss.started) {
                        m_Gameplay.defeat = DEFEAT_EXPLOSION;
                        m_Gameplay.damage_all[p ^ 1] = 1;
                        Audio_PlayEffect(14);
                    }
                    if (loss.finished) {
                        m_Gameplay.defeat = DEFEAT_BANNER;
                        const uint8_t winner = p ^ 1;
                        m_Gameplay.wins[winner]++;
                        m_Gameplay.session->winner = winner;
                        m_Gameplay.result_frame = 0;
                        Hud_DrawWins(
                            m_Gameplay.assets->gaiji, winner,
                            m_Gameplay.wins[winner]);
                    }
                }
            }
        }
    }
    Audio_UpdateEffects();
}

static void M_Exit(const GAMEPLAY_RESULT result)
{
    m_Gameplay.session->seed = m_Gameplay.frame;
    m_Gameplay.result = result;
    m_Gameplay.phase = GAMEPLAY_DONE;
}

static bool M_Draw(void)
{
    const STAGE_INTRO_ASSETS *const pictures = m_Gameplay.pictures;
    const GAMEPLAY_ASSETS *const assets = m_Gameplay.assets;
    for (uint8_t p = 0; p < 2; p++) {
        const uint8_t image = m_Gameplay.images[p];
        const BOMB_IMAGES bomb = { &pictures->shots[image][0],
                                   &pictures->shots[image][1],
                                   &assets->bombs[image] };
        Bomb_Draw(p, &bomb, &m_Gameplay.random, m_Gameplay.shift);
    }
    for (uint8_t p = 0; p < 2; p++) {
        const BOSS_INPUT boss = { .combat = M_Combat(),
                                  .palette = m_Gameplay.enemy->palette,
                                  .frame = m_Gameplay.frame };
        Boss_Draw(
            p, &pictures->shots[m_Gameplay.images[p]][1], &pictures->frame,
            &boss);
    }
    const PI_IMAGE *const normal[2] = {
        &pictures->shots[m_Gameplay.images[0]][0],
        &pictures->shots[m_Gameplay.images[1]][0]
    };
    Shots_Draw(normal, m_Gameplay.shift);
    Enemies_Draw(m_Gameplay.enemy, m_Gameplay.shift);
    const COMBAT_INPUT combat = M_Combat();
    Combat_HitFireballs(&m_Gameplay.random, &combat);
    Combat_DrawFireballs(m_Gameplay.enemy, &pictures->frame, m_Gameplay.shift);
    Effects_DrawHits(&pictures->frame, m_Gameplay.result_frame);
    for (uint8_t p = 0; p < 2; p++) {
        const PI_IMAGE *const extra = &pictures->shots[m_Gameplay.images[p]][1];
        Extra_Draw(p, normal[p], extra, &pictures->frame, m_Gameplay.shift);
        Charge_Draw(
            p, normal[p], extra, m_Gameplay.result_frame, m_Gameplay.shift[p]);
    }
    const BFNT *const players[2] = { &assets->players[m_Gameplay.images[0]],
                                     &assets->players[m_Gameplay.images[1]] };
    Player_Draw(
        players, &assets->rings, m_Gameplay.enemy, m_Gameplay.shift,
        m_Gameplay.result_frame, m_Gameplay.page_back != 0);
    Effects_DrawBursts();
    const BULLET_IMAGES bullets = {
        .normal = { normal[0], normal[1] },
        .extra = { &pictures->shots[m_Gameplay.images[0]][1],
                   &pictures->shots[m_Gameplay.images[1]][1] },
        .frame = &pictures->frame
    };
    Bullets_Draw(&bullets, m_Gameplay.shift);
    if (m_Gameplay.defeat == DEFEAT_BANNER) {
        Hud_DrawDefeat(
            &assets->loss, m_Gameplay.loser, m_Gameplay.result_frame);
        const bool story = m_Gameplay.session->mode == SESSION_STORY;
        const bool match = story
            ? m_Gameplay.session->winner == 0
            : m_Gameplay.wins[0] >= 2 || m_Gameplay.wins[1] >= 2;
        if (match) {
            Results_Draw(
                assets, m_Gameplay.session, m_Gameplay.loser ^ 1,
                m_Gameplay.result_frame);
        }
        const uint16_t finish =
            match ? (m_Gameplay.session->stage < 8 ? 320 : 460) : 160;
        if (m_Gameplay.result_frame == finish) {
            Hud_BeginCover();
        } else if (Hud_IsCovered()) {
            if (match || (story && m_Gameplay.session->lives == 0)) {
                Score_Commit(
                    m_Gameplay.session, match ? m_Gameplay.session->winner : 0);
                M_Exit(GAMEPLAY_COMPLETE);
            } else {
                if (story) {
                    m_Gameplay.session->lives--;
                }
                M_Retry();
            }
            return false;
        }
    }
    Hud_DrawGauges(m_Gameplay.enemy, m_Gameplay.result_frame);
    if (Score_Draw(m_Gameplay.session, assets->gaiji)) {
        Audio_PlayEffect(8);
    }
    const SPRITE_BANK *const portraits[2] = {
        &assets->portraits[m_Gameplay.images[0]],
        &assets->portraits[m_Gameplay.images[1]]
    };
    Hud_DrawWarnings(portraits);
    Hud_DrawIntro(&assets->round);
    Score_DrawCombos(assets->gaiji, m_Gameplay.result_frame);
    Hud_UpdateTransition();
    if (m_Gameplay.session->demo != 0) {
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
    m_Gameplay.frame++;
    m_Gameplay.result_frame++;
    if (m_Gameplay.result_frame % 64 == 0) {
        if (m_Gameplay.speed < 127) {
            m_Gameplay.speed++;
        }
        if (m_Gameplay.result_frame % 1024 == 0) {
            Random_Fill(&m_Gameplay.random);
            Player_AdvanceDamage();
        }
        if (m_Gameplay.result_frame < 2000) {
            Cpu_ResetFrame(0);
            Cpu_ResetFrame(1);
        }
    }
    m_Gameplay.phase = GAMEPLAY_UPDATE;
}

static void M_Pause(
    const GAMEPLAY_PHASE resume, const INPUT_FRAME *const raw,
    GAMEPLAY_EVENTS *const events)
{
    m_Gameplay.pause_resume = resume;
    m_Gameplay.pause_cpu =
        m_Gameplay.session->cpu[0] && m_Gameplay.session->cpu[1];
    Pause_Begin(m_Gameplay.pause_cpu);
    if (!m_Gameplay.pause_cpu) {
        m_Gameplay.input = *raw;
        events->sensed = true;
        Pause_Update(raw->single);
        Wait_ResetFrame(m_Gameplay.clock);
    }
    m_Gameplay.pause_edge = m_Gameplay.clock->edges;
    m_Gameplay.phase = GAMEPLAY_PAUSE;
}

RESULT Gameplay_Begin(
    SESSION *const session, const STAGE_INTRO_ASSETS *const pictures,
    const GAMEPLAY_ASSETS *const assets, const PI_IMAGE *const enemy,
    WAIT_CLOCK *const clock)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.session = session;
    m_Gameplay.pictures = pictures;
    m_Gameplay.assets = assets;
    m_Gameplay.enemy = enemy;
    m_Gameplay.clock = clock;
    for (uint8_t p = 0; p < 2; p++) {
        const int32_t character = Session_Character(session->paletted[p]);
        FAIL_IF(character < 0, "Invalid battle character");
        m_Gameplay.characters[p] = (uint8_t)character;
        m_Gameplay.images[p] = session->paletted[p] - 1;
    }
    MUST(Enemies_Begin(&assets->formations));
    Random_Init(&m_Gameplay.random, session->seed);
    Collision_Init();
    Player_Init(m_Gameplay.characters);
    Cpu_Init();
    Target_Init();
    Shots_Init();
    Charge_Init(m_Gameplay.characters);
    Bullets_Init();
    Combat_Init();
    Extra_Init(m_Gameplay.characters);
    Gauge_Init(m_Gameplay.characters);
    Boss_Init(m_Gameplay.characters);
    Bomb_Init(m_Gameplay.characters);
    Effects_Init();
    Hud_Init();
    Results_Init();
    Pause_Init();
    if (session->mode != SESSION_STORY) {
        m_Gameplay.safety[0] = m_Gameplay.safety[1] =
            session->cpu[0] && session->cpu[1]
            ? 65535
            : m_CpuSafety[session->options.rank];
    }
    m_Gameplay.cpu_damage = session->mode == SESSION_STORY && session->stage < 6
        ? 3 - session->stage / 2
        : 0;
    M_Round(false);
    Score_Begin(session);
    Background_Begin(&m_Gameplay.random, m_Gameplay.characters[1]);
    Wait_BeginProgram(clock);
    Video_CopyPage(0);
    Video_SetMode(VIDEO_200_LINES);
    Video_AccessPage(1);
    Video_ShowPage(0);
    m_Gameplay.page_front = 1;
    Palette_Import(enemy->palette);
    Palette_SetTone(100);
    Audio_ResetEffects();
    Hud_Wipe();
    Hud_DrawStatic(assets->gaiji, session, m_Gameplay.wins);
    Audio_StartSong();
    return OK;
}

GAMEPLAY_EVENTS Gameplay_Update(const INPUT_FRAME *const input)
{
    GAMEPLAY_EVENTS events = {};
    while (true) {
        switch (m_Gameplay.phase) {
        case GAMEPLAY_UPDATE:
            if (m_Gameplay.quit_requested) {
                M_Exit(GAMEPLAY_QUIT);
                break;
            }
            M_Update(input, &events);
            m_Gameplay.phase = GAMEPLAY_AFTER_PAUSE;
            if ((m_Gameplay.input.single & GAME_KEY_CANCEL) != 0) {
                M_Pause(GAMEPLAY_AFTER_PAUSE, input, &events);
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
                M_Pause(GAMEPLAY_FLASH_DELAY, input, &events);
            }
            break;
        case GAMEPLAY_FLASH_DELAY:
            Wait_ResetFrame(m_Gameplay.clock);
            m_Gameplay.phase = GAMEPLAY_FLASH_SHOW;
            break;
        case GAMEPLAY_FLASH_SHOW:
            if (m_Gameplay.clock->count1 == 0) {
                goto waiting;
            }
            m_Gameplay.phase =
                Hud_UpdateWarningFlash() ? GAMEPLAY_FLASH_POLL : GAMEPLAY_DRAW;
            break;
        case GAMEPLAY_PAUSE: {
            if (m_Gameplay.pause_edge == m_Gameplay.clock->edges) {
                goto waiting;
            }
            m_Gameplay.pause_edge = m_Gameplay.clock->edges;
            const PAUSE_RESULT pause = Pause_Update(input->single);
            if (pause != PAUSE_RESUME && !m_Gameplay.pause_cpu) {
                m_Gameplay.input = *input;
                events.sensed = true;
            }
            if (pause == PAUSE_WAIT) {
                if (!m_Gameplay.pause_cpu) {
                    Wait_ResetFrame(m_Gameplay.clock);
                }
                goto waiting;
            }
            m_Gameplay.quit_requested |= pause == PAUSE_QUIT;
            m_Gameplay.phase = m_Gameplay.pause_resume;
            break;
        }
        case GAMEPLAY_DRAW:
            for (uint8_t p = 0; p < 2; p++) {
                Hud_UpdateWarning(
                    p, m_Gameplay.assets->gaiji, m_Gameplay.enemy->palette);
            }
            Background_Update(
                &m_Gameplay.random, m_Gameplay.frame, m_Gameplay.result_frame);
            Background_Draw(m_Gameplay.enemy);
            if (M_Draw()) {
                m_Gameplay.phase = GAMEPLAY_PRESENT;
            }
            break;
        case GAMEPLAY_PRESENT:
            if (m_Gameplay.clock->count1 < m_Gameplay.reset_frames) {
                goto waiting;
            }
            Wait_ResetFrame(m_Gameplay.clock);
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
        case GAMEPLAY_DONE:
            goto waiting;
        }
    }
waiting:
    events.result = m_Gameplay.result;
    events.input = m_Gameplay.input;
    return events;
}

void Gameplay_Shutdown(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}

void Gameplay_GetView(GAMEPLAY_VIEW *const out)
{
    *out = (GAMEPLAY_VIEW) {
        .frame = m_Gameplay.frame,
        .result_frame = m_Gameplay.result_frame,
        .random_seed = m_Gameplay.random.seed,
        .random_ring_crc = Crc32_Compute(
            m_Gameplay.random.bytes, sizeof(m_Gameplay.random.bytes)),
        .random_cursor = m_Gameplay.random.cursor,
        .round = m_Gameplay.round,
        .wins = { m_Gameplay.wins[0], m_Gameplay.wins[1] },
        .centers = { Player_GetCenter(0), Player_GetCenter(1) },
        .players = { Player_GetHud(0), Player_GetHud(1) },
        .scores = { Score_GetValue(0), Score_GetValue(1) },
    };
}
