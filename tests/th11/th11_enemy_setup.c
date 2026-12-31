#include "tests/th11/th11_enemy_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_ecl_builder.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/bullet_pool.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/host.h"
#include "th11/frame_timer.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/item_pool.h"
#include "th11/laser_pool.h"
#include "th11/popup_pool.h"
#include "th11/progress.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"

#include "core/base/memory.h"

#include <string.h>

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const char *const m_Anms[] = { "enemy.anm", "backdrop.anm" };

static const TH11_ECL_INSTR m_Hold[] = {
    {
        .time = 10000,
        .opcode = ECL_OP_DELETE,
    },
};

static const TH11_ECL_INSTR m_Transition[] = {
    {
        .opcode = ECL_OP_PUSH_INT,
        .arg_count = 1,
        .word_count = 1,
        .words = { {
            .i = 123,
        }, },
    },
    {
        .opcode = ECL_OP_POP_INT,
        .param_mask = 1,
        .arg_count = 1,
        .word_count = 1,
        .words = { {
            .i = -9985,
        }, },
    },
    { .time = 10000, .opcode = ECL_OP_DELETE },
};

static SHOT_LIST m_EmptyLists[10];
static ANM_BUILDER m_Builder;
static uint8_t m_Ecl[32768];
static uint8_t m_Recording[REPLAY_STAGE_RECORD_SIZE];
static ANM_VM m_Primary;
static SHOT_TYPE m_ShotType;
// Marks a shot type loaded from the original, which the end frees.
static bool m_RetailShotType;
static PLAYER *const m_Player = &fake_PlayerState;
static PLAYER_MOVEMENT *const m_Movement = &fake_PlayerState.movement;
static PLAYER_SHOTS *const m_Shots = &fake_PlayerState.shots;
static ITEM_PLAYER m_ItemInput;
// Keeps the items from being collected.
static const int32_t m_ItemMode = PLAYER_MODE_DYING;
static BULLET_INPUT m_BulletInput;
static LASER_INPUT m_LaserInput;
static bool m_SpellActive;
static int32_t m_SpellId;
static int32_t m_Invulnerable;
static VEC3 m_Bounds;
static char *m_Directory;

static uint32_t M_Bits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

void EnemySetup_CheckFloat(const float actual, const float expected)
{
    CHECK_EQ_INT(M_Bits(actual), M_Bits(expected));
}

static int32_t M_CheckRectangle(const VEC3 pos, const VEC2 size)
{
    return 0;
}

static int32_t M_CheckCircle(const VEC3 pos, const float radius)
{
    return 0;
}

static void M_BeginCollision(void)
{
}

static void M_Files(const TH11_ECL_INSTR *const initial, const int32_t count)
{
    m_Directory = TestDir_Prepare("enemy-owner");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 64, "@");
    for (int32_t i = 0; i < ANM_BUILDER_MAX_SPRITES; i++) {
        AnmBuilder_AddSprite(anm, i, 0, 0, 12, 20);
    }
    // Covers every bullet type's script of bullet.anm, which the bullet and
    // laser pools check.
    for (int32_t i = 0; i < ANM_BUILDER_MAX_SCRIPTS; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        if (i == 0x8b) {
            const uint32_t first = 0x89;
            const uint32_t second = 0x8a;
            AnmBuilder_Instr(anm, script, 88, 0, 0, &first, 1);
            AnmBuilder_Instr(anm, script, 88, 0, 0, &second, 1);
        }
        if (i == 0x70) {
            const uint32_t random[] = { M_Bits(10004.0f), M_Bits(1.0f) };
            AnmBuilder_Instr(anm, script, 41, 0, 1, random, 2);
        }
        AnmBuilder_Instr(anm, script, 1, 30000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    const char *const names[] = {
        "enemy.anm",  "backdrop.anm", "bullet.anm",
        "player.anm", "ascii.anm",    "text.anm",
    };
    for (int32_t i = 0; i < 6; i++) {
        AnmBuilder_WriteFile(&m_Builder, m_Directory, names[i]);
    }
    TH11_ECL_INSTR root[65] = {};
    CHECK(count < 64);
    memcpy(root, initial, (size_t)count * sizeof(*initial));
    root[count] = m_Hold[0];
    const TH11_ECL_SUB subs[] = {
        { "MBossCard2_at2", m_Hold, 1 },
        { "child", m_Hold, 1 },
        { "main", root, count + 1 },
        { "other", m_Transition, 3 },
    };
    const size_t size = Th11Ecl_BuildListing(
        m_Ecl, sizeof(m_Ecl), m_Anms, 2, nullptr, 0, subs, 4);
    Th11Data_WriteFile(m_Directory, "stage01.ecl", m_Ecl, size);
    const char *const broken_anms[] = { "enemy.anm", "absent.anm" };
    const size_t broken_size = Th11Ecl_BuildListing(
        m_Ecl, sizeof(m_Ecl), broken_anms, 2, nullptr, 0, subs, 4);
    Th11Data_WriteFile(m_Directory, "stage02.ecl", m_Ecl, broken_size);
}

static void M_ResetOwners(void)
{
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText("IPAGothic"), LOG_LEVEL_ERROR));
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    GameTime_Resume();
    Render_Reset();
    Session_Reset();
    Progress_Reset();
    Sound_Reset();
    Random_Seed(0x1234);
    Random_SeedEffects(0x5678);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_BombState, 0, sizeof(fake_BombState));
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    memset(&m_Primary, 0, sizeof(m_Primary));
    memset(&m_ShotType, 0, sizeof(m_ShotType));
    memset(&m_ItemInput, 0, sizeof(m_ItemInput));
    memset(&m_BulletInput, 0, sizeof(m_BulletInput));
    memset(&m_LaserInput, 0, sizeof(m_LaserInput));
    m_SpellActive = false;
    m_SpellId = 0;
    m_Invulnerable = 0;
    memset(m_Recording, 0, sizeof(m_Recording));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    fake_Replay.recording_stage = m_Recording;
}

static void M_CreateOwners(void)
{
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(m_Movement, &m_ShotType, &m_Primary),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_CreateShots(m_Shots, m_Movement), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Session_StartGame(0, 0), LOG_LEVEL_ERROR));
    m_Player->mode = PLAYER_MODE_ALIVE;
    FrameTimer_Reset(&m_Player->state_timer);
    m_ItemInput.collect_min = &m_Bounds;
    m_ItemInput.collect_max = &m_Bounds;
    m_ItemInput.attract_min = &m_Bounds;
    m_ItemInput.attract_max = &m_Bounds;
    m_ItemInput.focused_min = &m_Bounds;
    m_ItemInput.focused_max = &m_Bounds;
    m_ItemInput.mode = &m_ItemMode;
    CHECK(Result_Log(
        ItemPool_Register(m_Movement, &m_ItemInput), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PopupPool_Register(&m_Movement->pos), LOG_LEVEL_ERROR));
    m_BulletInput.player_pos = &m_Movement->pos;
    m_BulletInput.check_rectangle = M_CheckRectangle;
    m_BulletInput.check_circle = M_CheckCircle;
    m_BulletInput.spell_active = &m_SpellActive;
    m_BulletInput.spell_id = &m_SpellId;
    CHECK(Result_Log(BulletPool_Register(&m_BulletInput), LOG_LEVEL_ERROR));
    m_LaserInput.shots = m_Shots;
    m_LaserInput.player_pos = &m_Movement->pos;
    m_LaserInput.player_half_size = &m_Player->half_size;
    m_LaserInput.player_mode = &m_Player->mode;
    m_LaserInput.player_flags = &m_Player->flags;
    m_LaserInput.invulnerable_frames = &m_Invulnerable;
    m_LaserInput.begin_collision = M_BeginCollision;
    CHECK(Result_Log(LaserPool_Register(&m_LaserInput), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        SpellCard_Register(&fake_PlayerState.movement.pos), LOG_LEVEL_ERROR));
    Gui_HideBoss();
    Gui_HideBossMarker();
    Gui_ClearBossSections();
    Gui_SetBossBlocked(false);
}

void EnemySetup_BeginWith(
    const TH11_ECL_INSTR *const initial, const int32_t count)
{
    M_Files(initial, count);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    M_ResetOwners();
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(ASCII_SLOT, "ascii.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    m_ShotType.power_levels = 4;
    m_ShotType.power_unit = 20;
    m_ShotType.list_count = 10;
    m_ShotType.lists = m_EmptyLists;
    M_CreateOwners();
}

void EnemySetup_Begin(void)
{
    EnemySetup_BeginWith(m_Hold, 0);
}

void EnemySetup_End(void)
{
    EnemyPool_Remove();
    LaserPool_Remove();
    BulletPool_Remove();
    SpellCard_Remove();
    ItemPool_Remove();
    PopupPool_Remove();
    Player_DestroyShots(m_Shots);
    Player_DestroyMovement(m_Movement);
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Anm_ShutdownText();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
    if (m_RetailShotType) {
        Player_FreeShotType(&m_ShotType);
        m_RetailShotType = false;
    }
}

ENEMY *EnemySetup_Spawn(void)
{
    const ENEMY_SPAWN spawn = {
        .pos = { 0, 100, 0 },
        .life = 100,
        .score = 1000,
    };
    return EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
}

void EnemySetup_SpawnBoss(void)
{
    EnemyPool_AssignBoss(0, EnemySetup_Spawn());
}

void EnemySetup_Run(const int32_t frames)
{
    EnemyPool_SetEnabled(true);
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

ECL_STEP EnemySetup_Exec(
    ENEMY *const enemy, const int16_t opcode, ECL_ARG *const args,
    const int32_t count, const uint16_t mask)
{
    const ECL_INSTR instr = {
        .opcode = opcode,
        .args = args,
        .word_count = count,
        .arg_count = (uint8_t)count,
        .param_mask = mask,
        .target = EnemyEcl_FindSub("other"),
    };
    return enemy->host.execute(enemy, &enemy->script, &instr);
}

void EnemySetup_Int(
    ENEMY *const enemy, const int16_t opcode, const int32_t value)
{
    ECL_ARG args[] = { { .i = value } };
    EnemySetup_Exec(enemy, opcode, args, 1, 0);
}

void EnemySetup_BeginRetail(void)
{
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    M_ResetOwners();
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "pl00.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(ASCII_SLOT, "ascii.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Player_LoadShotType("pl00a.sht", &m_ShotType), LOG_LEVEL_ERROR));
    m_RetailShotType = true;
    M_CreateOwners();
}
