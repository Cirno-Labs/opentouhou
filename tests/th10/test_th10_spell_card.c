#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/bullet_pool.h"
#include "th10/effect_pool.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/progress.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/spell_card.h"
#include "th10/stage.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

#define M_NAME "Test Sign"
#define M_NAME_AT 4 // the word after the operands
#define M_FRAMES 3600
// The bonus of stage 1 at the faith that a game starts with.
#define M_BONUS ((1 * 3 + 10) * SESSION_FAITH_MIN * 10)

// The scripts of bullet.anm up to the ring's, 417, which the ANM builder
// cannot hold.
#define M_RING_ANM_SCRIPTS 418
#define M_ANM_HEADER_SIZE 0x40
// The scripts of stage 1's enemy files, up to the first card's effect.
#define M_ENEMY_SCRIPTS 16
#define M_FIRST_EFFECT_SCRIPT 15
#define M_LATER_EFFECT_SCRIPT 14
#define M_LAYER 15 // of the card's effect
// The header, the script table, the one script, a stop and the end, and
// the name "@" of a blank texture.
#define M_RING_ANM_SIZE (M_ANM_HEADER_SIZE + M_RING_ANM_SCRIPTS * 8 + 18)

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static_assert(M_RING_ANM_SIZE <= sizeof(m_Bytes));
static char *m_Directory = nullptr;

// Writes bullet.anm: a blank 64 by 64 ANM whose M_RING_ANM_SCRIPTS
// scripts all stop at once.
static void M_WriteRingAnm(void)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    // The script count, the size, the name and the version, at their
    // header words.
    int32_t header[11] = {};
    header[1] = M_RING_ANM_SCRIPTS;
    header[3] = 64;
    const int32_t script = M_ANM_HEADER_SIZE + M_RING_ANM_SCRIPTS * 8;
    header[4] = 64;
    header[7] = script + 16;
    header[10] = 4;
    memcpy(m_Bytes, header, sizeof(header));
    for (int32_t i = 0; i < M_RING_ANM_SCRIPTS; i++) {
        const int32_t entry[2] = { i, script };
        memcpy(&m_Bytes[M_ANM_HEADER_SIZE + i * 8], entry, sizeof(entry));
    }
    const uint16_t stop[4] = { 63, 8, 0, 0 };
    const uint16_t end[4] = { 0xffff, 0, 0, 0 };
    memcpy(&m_Bytes[script], stop, sizeof(stop));
    memcpy(&m_Bytes[script + 8], end, sizeof(end));
    m_Bytes[script + 16] = '@';
    Th10Data_WriteFile(m_Directory, "bullet.anm", m_Bytes, M_RING_ANM_SIZE);
}

// Writes enemy.anm and stgenm01.anm, whose M_ENEMY_SCRIPTS scripts show
// sprite 0 and stop.
static void M_WriteEnemyAnms(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 16, 16, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    const uint32_t args[1] = { 0 };
    for (int32_t i = 0; i < M_ENEMY_SCRIPTS; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "enemy.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "stgenm01.anm");
}

// Registers the enemies and the spell card on stage 1 of a new game, and
// spawns boss 0 with life, which waits.
static ENEMY *M_Setup(const char *const case_name, const int32_t life)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 10000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteRingAnm();
    M_WriteEnemyAnms();
    const char *const anms[] = { "enemy.anm", "stgenm01.anm" };
    const size_t size = Th10Ecl_BuildListing(
        m_Bytes, sizeof(m_Bytes), anms, 2, nullptr, 0, subs, 1);
    Th10Data_WriteFile(m_Directory, "stage01.ecl", m_Bytes, size);
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.state = PLAYER_ALIVE;
    fake_PlayerState.pos.y = 400.0f;
    memset(&fake_Item, 0, sizeof(fake_Item));
    Session_Reset();
    Session_SetStage(STAGE_1);
    Session_StartGame(0, 0);
    Progress_Reset();
    Sound_Reset();
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(SpellCard_Register(), LOG_LEVEL_ERROR));
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f }, .life = life };
    ENEMY *const boss = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    boss->flags |= ENEMY_FLAG_BOSS;
    boss->death_script = -1;
    EnemyPool_AssignBoss(0, boss);
    return boss;
}

static void M_Teardown(void)
{
    SpellCard_Remove();
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Runs the spell start opcode of card for boss, with M_NAME encrypted as
// the scripts hold it.
static void M_RunStart(
    ENEMY *const boss, const ECL_OP opcode, const int32_t card)
{
    ECL_ARG args[TH10_ECL_WORD_COUNT] = {};
    const int32_t length = (int32_t)sizeof(M_NAME);
    args[0].i = card;
    args[1].i = M_FRAMES;
    args[3].i = length;
    uint8_t *const text = (uint8_t *)&args[M_NAME_AT];
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (int32_t i = 0; i < length; i++) {
        text[i] = (uint8_t)(M_NAME[i] ^ key);
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    ECL_INSTR instr = {
        .opcode = opcode,
        .arg_count = 4,
        .args = args,
        .word_count = M_NAME_AT + (length + 3) / 4,
    };
    EnemyEcl_StartSpell(boss, &boss->script.root, &instr);
}

// Runs the opcode SPELL_START_DIFFICULTY of card for boss.
static void M_StartSpell(ENEMY *const boss, const int32_t card)
{
    M_RunStart(boss, ECL_OP_SPELL_START_DIFFICULTY, card);
}

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

static const SPELL_CARD_HISTORY *M_History(const int32_t card, const bool all)
{
    const SCORE_RECORD *const record =
        all ? &g_Progress->records[SCORE_ALL_SHOTS] : Progress_GetRecord(0, 0);
    return &record->spell_cards[card];
}

TEST(a_card_counts_its_attempt_and_sets_its_bonus_from_faith)
{
    ENEMY *const boss = M_Setup("th10/spell_card/start", 1000);
    M_StartSpell(boss, 4);
    const int32_t card = 4 + g_Session->run.difficulty;
    CHECK(g_SpellCard->active && g_SpellCard->capture);
    CHECK_EQ_INT(g_SpellCard->card, card);
    CHECK_EQ_STR(g_SpellCard->name, M_NAME);
    CHECK_EQ_INT(g_SpellCard->bonus, M_BONUS);
    CHECK_EQ_INT(g_SpellCard->start_bonus, M_BONUS);
    CHECK_EQ_INT(M_History(card, false)->attempts, 1);
    CHECK_EQ_INT(M_History(card, true)->attempts, 1);
    CHECK_EQ_STR((const char *)M_History(card, true)->name, M_NAME);
    M_Teardown();
}

TEST(the_plain_start_keeps_the_card_and_the_others_add_the_difficulty)
{
    ENEMY *const boss = M_Setup("th10/spell_card/forms", 1000);
    Session_SetDifficulty(DIFFICULTY_HARD);
    M_RunStart(boss, ECL_OP_SPELL_START, 8);
    CHECK_EQ_INT(g_SpellCard->card, 8);
    CHECK_EQ_STR(g_SpellCard->name, M_NAME);
    M_RunStart(boss, ECL_OP_SPELL_START_ALT, 8);
    CHECK_EQ_INT(g_SpellCard->card, 8);
    M_RunStart(boss, ECL_OP_SPELL_START_DIFFICULTY, 8);
    CHECK_EQ_INT(g_SpellCard->card, 8 + DIFFICULTY_HARD);
    M_RunStart(boss, ECL_OP_SPELL_START_DIFFICULTY_1, 8);
    CHECK_EQ_INT(g_SpellCard->card, 8 + DIFFICULTY_HARD - 1);
    M_RunStart(boss, ECL_OP_SPELL_START_DIFFICULTY_2, 8);
    CHECK_EQ_INT(g_SpellCard->card, 8 + DIFFICULTY_HARD - 2);
    M_Teardown();
}

TEST(the_bonus_falls_from_the_fifth_second_and_the_stage_hides)
{
    ENEMY *const boss = M_Setup("th10/spell_card/fall", 1000);
    M_StartSpell(boss, 0);
    M_Run(60);
    CHECK(!g_Stage->objects_hidden);
    M_Run(1);
    CHECK(g_Stage->objects_hidden);
    M_Run(300 - 61);
    CHECK_EQ_INT(g_SpellCard->bonus, M_BONUS);
    M_Run(1);
    int32_t bonus = M_BONUS - (M_BONUS - M_BONUS / 10) / (M_FRAMES - 300);
    bonus -= bonus % 10;
    CHECK_EQ_INT(g_SpellCard->bonus, bonus);
    SpellCard_FreezeBonus(true);
    M_Run(10);
    CHECK_EQ_INT(g_SpellCard->bonus, bonus);
    M_Teardown();
}

TEST(a_capture_pays_a_tenth_of_the_bonus_and_counts)
{
    ENEMY *const boss = M_Setup("th10/spell_card/capture", 1000);
    M_StartSpell(boss, 0);
    M_Run(61);
    SpellCard_End();
    CHECK(!g_SpellCard->active);
    CHECK(!g_Stage->objects_hidden);
    CHECK_EQ_INT(g_Session->score.value, M_BONUS / 10);
    const int32_t card = g_Session->run.difficulty;
    CHECK_EQ_INT(M_History(card, false)->captures, 1);
    CHECK_EQ_INT(M_History(card, true)->captures, 1);
    M_Teardown();
}

TEST(a_hit_from_the_second_second_loses_the_capture)
{
    ENEMY *const boss = M_Setup("th10/spell_card/hit", 1000);
    M_StartSpell(boss, 0);
    M_Run(59);
    SpellCard_LoseCapture();
    CHECK(g_SpellCard->capture);
    M_Run(1);
    SpellCard_LoseCapture();
    CHECK(!g_SpellCard->capture);
    CHECK_EQ_INT(g_SpellCard->bonus, 0);
    SpellCard_End();
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(M_History(g_SpellCard->card, false)->captures, 0);
    M_Teardown();
}

TEST(a_bomb_from_the_second_second_deals_more_in_and_out_of_its_radius)
{
    ENEMY *const boss = M_Setup("th10/spell_card/bomb", 1000);
    CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
    const VEC3 near = { 10.0f, 0.0f, 0.0f };
    const VEC3 far = { 100.0f, 0.0f, 0.0f };
    M_StartSpell(boss, 0);
    M_Run(59);
    CHECK(Bomb_Start((VEC3) {}).started);
    CHECK_EQ_INT(Bomb_CalcDamage(near), 3);
    CHECK_EQ_INT(Bomb_CalcDamage(far), 0);
    Bomb_Reset();
    M_Run(1);
    CHECK(Bomb_Start((VEC3) {}).started);
    CHECK_EQ_INT(Bomb_CalcDamage(near), 38);
    CHECK_EQ_INT(Bomb_CalcDamage(far), 26);
    Bomb_Reset();
    M_Teardown();
}

TEST(a_frozen_bonus_survives_a_time_out)
{
    ENEMY *const boss = M_Setup("th10/spell_card/time_out", 1000);
    M_StartSpell(boss, 0);
    M_Run(60);
    SpellCard_FreezeBonus(true);
    SpellCard_TimeOut();
    CHECK(g_SpellCard->capture);
    M_StartSpell(boss, 0);
    M_Run(60);
    SpellCard_TimeOut();
    CHECK(!g_SpellCard->capture);
    M_Teardown();
}

TEST(stop_spell_ring_lets_the_ring_go_and_keeps_the_card)
{
    ENEMY *const boss = M_Setup("th10/spell_card/stop_ring", 1000);
    CHECK(Result_Log(
        Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    M_StartSpell(boss, 0);
    const ANM_ID ring = g_SpellCard->ring;
    CHECK(ring != 0 && Anm_Find(ring) != nullptr);
    ECL_INSTR instr = { .opcode = ECL_OP_STOP_SPELL_RING };
    EnemyEcl_StopSpellRing(boss, &boss->script.root, &instr);
    CHECK_EQ_INT((int32_t)g_SpellCard->ring, 0);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(ring) == nullptr);
    CHECK(g_SpellCard->active && g_SpellCard->capture);
    M_Run(61);
    SpellCard_End();
    CHECK_EQ_INT(g_Session->score.value, M_BONUS / 10);
    M_Teardown();
}

// Returns whether a VM of the stage's second listed file runs script on
// the card's layer.
static bool M_RunsEffect(const int32_t script)
{
    Anm_UpdatePrimary();
    const int32_t slot = EnemyEcl_GetAnmSlot(2);
    for (ANM_VM *vm = Anm_GetLayer(M_LAYER); vm != nullptr;
         vm = vm->next_in_layer) {
        if (vm->file == slot && vm->script_index == script) {
            return true;
        }
    }
    return false;
}

TEST(stage_1_starts_its_first_effect_for_its_first_two_cards_only)
{
    ENEMY *boss = M_Setup("th10/spell_card/stage_1_effect", 1000);
    M_RunStart(boss, ECL_OP_SPELL_START, 1);
    CHECK(M_RunsEffect(M_FIRST_EFFECT_SCRIPT));
    CHECK(!M_RunsEffect(M_LATER_EFFECT_SCRIPT));
    SpellCard_End();
    M_Teardown();
    boss = M_Setup("th10/spell_card/stage_1_later_effect", 1000);
    M_RunStart(boss, ECL_OP_SPELL_START, 2);
    CHECK(M_RunsEffect(M_LATER_EFFECT_SCRIPT));
    CHECK(!M_RunsEffect(M_FIRST_EFFECT_SCRIPT));
    SpellCard_End();
    M_Teardown();
}

TEST(a_boss_takes_a_fifth_of_the_damage_during_a_card)
{
    ENEMY *const boss = M_Setup("th10/spell_card/damage", 1000);
    boss->invulnerable_timer.current = 0;
    Chain_RunCalc();
    fake_Player.damage = 12;
    Chain_RunCalc();
    CHECK_EQ_INT(boss->life, 988);
    M_StartSpell(boss, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(boss->life, 986);
    fake_Player.damage = 3;
    Chain_RunCalc();
    CHECK_EQ_INT(boss->life, 985);
    M_Teardown();
}
