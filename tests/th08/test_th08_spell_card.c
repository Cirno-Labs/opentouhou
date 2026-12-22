#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "tests/th08/th08_notes.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/game_time.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/gfx/draw.h"
#include "stg/chain.h"
#include "stg/note.h"

#include <string.h>

#define M_SPRITE_OP 3
#define M_STOP_OP 20
#define M_CARD 10
#define M_BONUS 1000000u
#define M_TIME 1800 // 30 seconds

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static char *m_Directory;
static ENEMY m_Enemy;

// Writes name with sprites 0 to count - 1 and scripts 0 to scripts - 1,
// each script showing sprite 0 and stopping.
static void M_WriteAnm(
    const char *const name, const int32_t count, const int32_t scripts)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    for (int32_t i = 0; i < count; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 16.0f, 16.0f);
    }
    for (int32_t i = 0; i < scripts; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, M_SPRITE_OP, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, M_STOP_OP, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_SetUp(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    M_WriteAnm("ascii.anm", 0x92, 5);
    M_WriteAnm("text.anm", 9, 9);
    M_WriteAnm("face_cdbg.anm", 4, 4);
    M_WriteAnm("face_rm00.anm", 4, 4);
    M_WriteAnm("face_yk00.anm", 4, 4);
    M_WriteAnm("face_st01.anm", 4, 4);
    M_WriteAnm("face_st06.anm", 4, 4);
    M_WriteAnm("face_st07.anm", 4, 4);
    GfxRecorder_Start();
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(1, "ascii.anm", 0), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    Chain_Init();
    GameTime_Resume();
    Sound_Reset();
    Progress_Reset();
    Session_Reset();
    Session_SetStage(STAGE_1);
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Enemy, 0, sizeof(fake_Enemy));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    m_Enemy.index = 3;
    m_Enemy.flags.active = true;
    m_Enemy.callbacks.time = M_TIME;
    m_Enemy.move.pos = (VEC3) { 192.0f, 100.0f, 0.0f };
    CHECK(Result_Log(SpellCard_Register(), LOG_LEVEL_ERROR));
}

static void M_TearDown(void)
{
    SpellCard_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

static void M_Start(void)
{
    SpellCard_Start(M_CARD, "Sign", 0, M_BONUS, &m_Enemy, "", "", "");
}

static void M_Frames(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

static const EFFECT *M_Ring(void)
{
    return &fake_Effect.reserved[1];
}

TEST(a_card_starts_with_its_bonus_and_ring)
{
    M_SetUp("start");
    M_Start();
    CHECK(g_SpellCard->active);
    CHECK(g_SpellCard->capture);
    CHECK(!g_SpellCard->last_spell);
    CHECK_EQ_INT(g_SpellCard->card, M_CARD);
    CHECK_EQ_INT(g_SpellCard->enemy_index, 3);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, (int32_t)M_BONUS);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus_step, 857143 / 30);
    CHECK_EQ_INT(g_SpellCard->time_left.current, M_TIME);
    CHECK(g_SpellCard->effect == M_Ring());
    CHECK_EQ_INT(fake_Effect.reserved_types[1], EFFECT_RING + 4);
    CHECK(M_Ring()->radius == 256.0f);
    CHECK_EQ_INT(fake_Bullet.clear_to_items_count, 1);
    CHECK_EQ_INT((int32_t)g_Progress->spell_cards[M_CARD].attempts[0], 1);
    CHECK_EQ_INT(g_SpellCard->spell_banner.bar.pending_interrupt, 1);
    CHECK_EQ_INT(g_SpellCard->spell_banner.score_bar.pending_interrupt, 1);
    M_TearDown();
}

TEST(the_bonus_counts_down_in_tens)
{
    M_SetUp("countdown");
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 999520);
    M_Frames(59);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 971200);
    CHECK_EQ_INT(g_SpellCard->time_left.current, M_TIME - 60);
    SpellCard_FreezeBonus(true);
    M_Frames(10);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 971200);
    M_TearDown();
}

TEST(a_time_orb_adds_to_the_bonus_up_to_the_start)
{
    M_SetUp("add_bonus");
    M_Start();
    M_Frames(60);
    const uint32_t step = g_SpellCard->bonus_step;
    SpellCard_AddBonus(8000);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 979200);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus_step, (int32_t)step + 66);
    SpellCard_AddBonus(80000);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, (int32_t)M_BONUS);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus_step, (int32_t)step + 66);
    SpellCard_FreezeBonus(true);
    SpellCard_AddBonus(-8000);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, (int32_t)M_BONUS);
    M_TearDown();
}

TEST(a_capture_pays_its_bonus_and_time_orbs_as_the_ring_closes)
{
    M_SetUp("capture");
    M_Start();
    M_Frames(60);
    SpellCard_End();
    CHECK(!g_SpellCard->active);
    CHECK(g_SpellCard->captured);
    CHECK(g_SpellCard->bonus_pending);
    CHECK_EQ_INT(g_SpellCard->captured_bonus, 971200);
    CHECK_EQ_INT(g_SpellCard->time_orb_bonus, 1000);
    CHECK(g_SpellCard->capture_effect == M_Ring());
    CHECK(g_SpellCard->effect == nullptr);
    CHECK_EQ_INT(g_Session->stats.spell_cards_captured, 1);
    CHECK_EQ_INT((int32_t)g_Progress->spell_cards[M_CARD].captures[0], 1);
    CHECK_EQ_INT(fake_Bullet.clear_with_bonus_count, 1);
    CHECK_EQ_INT(fake_Enemy.clear_count, 1);
    CHECK_EQ_INT(fake_Player.bomb_cooldown, 16);
    CHECK_EQ_INT(fake_Player.invulnerable_frames, 70);
    CHECK_EQ_INT(fake_Gui.spell_failed_popup_count, 0);
    fake_Effect.reserved[1].timer.current = 9;
    M_Frames(1);
    CHECK_EQ_INT(fake_Item.spawn_count, 13);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_GRAZE_TIME_ORB);
    CHECK_EQ_INT(g_SpellCard->time_orb_bonus, 986);
    const int32_t orbs = g_Session->night.time_orbs;
    fake_Effect.reserved[1].timer.current = 130;
    M_Frames(1);
    CHECK(g_SpellCard->capture_effect == nullptr);
    CHECK(!M_Ring()->active);
    CHECK(!g_SpellCard->bonus_pending);
    CHECK_EQ_INT(fake_Gui.spell_bonus, 971200);
    CHECK_EQ_INT(g_Session->night.time_orbs, orbs + 986);
    CHECK_EQ_INT(g_SpellCard->time_orb_bonus, 0);
    M_TearDown();
}

TEST(the_time_orbs_of_a_capture_fall_with_the_time_left)
{
    M_SetUp("capture_late");
    M_Start();
    M_Frames(M_TIME - 600);
    SpellCard_End();
    const int32_t full = M_TIME - M_TIME / 7;
    CHECK_EQ_INT(g_SpellCard->time_orb_bonus, 420 * 900 / (full - 180) + 100);
    M_TearDown();
}

TEST(a_bomb_loses_the_capture)
{
    M_SetUp("bomb");
    M_Start();
    SpellCard_LoseCaptureToBomb();
    CHECK(!g_SpellCard->capture);
    CHECK(g_SpellCard->bombed);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 0);
    M_Frames(1);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 0);
    SpellCard_End();
    CHECK(!g_SpellCard->captured);
    CHECK(!M_Ring()->active);
    CHECK(g_SpellCard->effect == nullptr);
    CHECK_EQ_INT(fake_Gui.spell_failed_popup_count, 1);
    CHECK(!fake_Gui.spell_failed_last);
    CHECK_EQ_INT(fake_Bullet.clear_with_bonus_count, 1);
    CHECK_EQ_INT(g_Session->stats.spell_cards_captured, 0);
    M_TearDown();
}

TEST(a_death_loses_the_capture_without_bombing)
{
    M_SetUp("death");
    M_Start();
    SpellCard_LoseCapture();
    CHECK(!g_SpellCard->capture);
    CHECK(!g_SpellCard->bombed);
    SpellCard_End();
    CHECK(!g_SpellCard->captured);
    CHECK_EQ_INT(fake_Gui.spell_failed_popup_count, 1);
    M_TearDown();
}

TEST(a_time_out_ends_without_a_clear_bonus)
{
    M_SetUp("time_out");
    M_Start();
    SpellCard_TimeOut();
    CHECK(g_SpellCard->timed_out);
    SpellCard_End();
    CHECK(!g_SpellCard->captured);
    CHECK_EQ_INT(fake_Bullet.clear_with_bonus_count, 0);
    CHECK_EQ_INT(fake_Gui.spell_failed_popup_count, 1);
    M_TearDown();
}

TEST(a_last_spell_turns_the_ring_and_keeps_its_state_once_captured)
{
    M_SetUp("last_spell");
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    M_Start();
    CHECK(g_SpellCard->last_spell);
    CHECK_EQ_INT(fake_Effect.reserved_types[1], EFFECT_RING + 17);
    M_Frames(1);
    CHECK(M_Ring()->angle < 0.0f);
    SpellCard_End();
    CHECK(g_Session->fight.last_spell == SESSION_LAST_SPELL_CAPTURED);
    M_TearDown();
}

TEST(a_failed_last_spell_ends_it)
{
    M_SetUp("last_spell_failed");
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    M_Start();
    SpellCard_LoseCapture();
    SpellCard_End();
    CHECK(g_Session->fight.last_spell == SESSION_LAST_SPELL_NONE);
    CHECK(fake_Gui.spell_failed_last);
    M_TearDown();
}

TEST(a_kept_card_climbs_back_to_the_kept_bonus)
{
    M_SetUp("kept");
    m_Enemy.flags.keep_spell_card = true;
    M_Start();
    CHECK_EQ_INT((int32_t)g_SpellCard->start_bonus, SPELL_CARD_KEPT_BONUS);
    M_Frames(10);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, (int32_t)M_BONUS);
    SpellCard_End();
    CHECK_EQ_INT(g_SpellCard->time_orb_bonus, 700);
    CHECK(!m_Enemy.flags.keep_spell_card);
    M_TearDown();
}

TEST(the_card_aborts_when_its_boss_is_gone)
{
    M_SetUp("abort");
    M_Start();
    m_Enemy.flags.active = false;
    M_Frames(1);
    CHECK(!g_SpellCard->active);
    CHECK(g_SpellCard->effect == M_Ring());
    M_TearDown();
}

TEST(a_name_only_card_shows_no_score_bar)
{
    M_SetUp("name_only");
    SpellCard_StartNameOnly("Resurrection");
    CHECK(g_SpellCard->name_only);
    CHECK(!g_SpellCard->active);
    CHECK_EQ_INT(g_SpellCard->spell_banner.bar.pending_interrupt, 1);
    CHECK_EQ_INT(g_SpellCard->spell_banner.score_bar.pending_interrupt, 0);
    SpellCard_EndName();
    CHECK_EQ_INT(g_SpellCard->spell_banner.bar.pending_interrupt, 2);
    CHECK_EQ_INT(g_SpellCard->spell_banner.score_bar.pending_interrupt, 0);
    M_TearDown();
}

TEST(a_bomb_shows_and_ends_its_banner)
{
    M_SetUp("bomb_name");
    SpellCard_ShowBombName(1, "Bomb", 2);
    const SPELL_CARD_BOMB_BANNER *const bomb = &g_SpellCard->bomb_banner;
    CHECK_EQ_INT(bomb->portrait.sprite, 0x840 + 0x10);
    CHECK_EQ_INT(bomb->glow.sprite, 0x8c0 + 2);
    CHECK_EQ_INT(bomb->bar.pending_interrupt, 1);
    SpellCard_EndBombName();
    CHECK_EQ_INT(bomb->name.pending_interrupt, 1);
    CHECK_EQ_INT(bomb->bar.pending_interrupt, 2);
    M_TearDown();
}

// Draws one tick of the banners and returns how many quads it drew.
static int32_t M_DrawTick(uint64_t ids[16])
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const int32_t count = GfxRecorder_QuadCount();
    CHECK(count <= 16);
    for (int32_t i = 0; i < count; i++) {
        ids[i] = GfxRecorder_QuadId(i);
    }
    return count;
}

TEST(the_bomb_banner_blends_between_ticks)
{
    M_SetUp("bomb_blend");
    // The banners draw in the playfield's viewport, which culls: open it
    // to the whole screen, where the bomb banner slides in.
    Playfield_Reset();
    Playfield_SetViewport(true);
    SpellCard_ShowBombName(1, "Bomb", 2);
    M_Frames(1);
    uint64_t old[16] = {};
    const int32_t count = M_DrawTick(old);
    CHECK(count > 0);
    uint64_t now[16] = {};
    CHECK_EQ_INT(M_DrawTick(now), count);
    for (int32_t i = 0; i < count; i++) {
        CHECK(now[i] != 0);
        CHECK(now[i] == old[i]);
    }
    M_TearDown();
}

// Moves the score bar to x, draws a tick and returns the index of the
// quad of the bonus's last digit.
static int32_t M_DrawLastDigit(const float x)
{
    SPELL_CARD *const sc = (SPELL_CARD *)g_SpellCard;
    sc->spell_banner.score_bar.pos = (VEC3) { x, 100.0f, 0.0f };
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const ANM_VM *const digit = &sc->spell_banner.score_digit;
    const uint64_t first = (uint64_t)digit->presentation_generation << 32;
    int32_t index = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id >> 32 == first >> 32) {
            // The bonus has 8 places, then 3 for each count.
            CHECK(id - first < 14);
            if (id - first == 7) {
                index = i;
            }
        }
    }
    CHECK(index >= 0);
    return index;
}

TEST(the_score_digits_blend_between_ticks)
{
    M_SetUp("score_blend");
    // The banners draw in the play area's viewport, which culls.
    Playfield_Reset();
    Playfield_Update();
    M_Start();
    M_Frames(1);
    int32_t index = M_DrawLastDigit(200.0f);
    const float old = GfxRecorder_Quad(index)->vertices[0].position.x;
    index = M_DrawLastDigit(220.0f);
    const float now = GfxRecorder_Quad(index)->vertices[0].position.x;
    CHECK(now == old + 20.0f);
    CHECK(GfxRecorder_Blend(0.5f, index)[0].position.x == old + 10.0f);
    M_TearDown();
}

TEST(swapped_boss_faces_show_the_last_boss_until_added_again)
{
    M_SetUp("swap");
    SpellCard_Remove();
    Session_SetStage(STAGE_6B);
    CHECK(Result_Log(SpellCard_Register(), LOG_LEVEL_ERROR));
    SpellCard_SwapBossFaces();
    CHECK_EQ_INT(SpellCard_FaceSprite(1), 0x840 + 0x10);
    CHECK_EQ_INT(SpellCard_FaceSprite(3), 0x840 + 0x20);
    SpellCard_Start(M_CARD, "Sign", 1, M_BONUS, &m_Enemy, "", "", "");
    const SPELL_CARD_SPELL_BANNER *const spell = &g_SpellCard->spell_banner;
    CHECK_EQ_INT(spell->portrait.sprite, 0x840 + 0x30 + 1);
    SpellCard_Remove();
    CHECK(Result_Log(SpellCard_Register(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(SpellCard_FaceSprite(2), 0x840 + 0x20);
    M_TearDown();
}

TEST(the_ring_follows_the_boss_unless_fixed)
{
    M_SetUp("follow");
    M_Start();
    m_Enemy.move.pos.x = 320.0f;
    m_Enemy.move.origin.x = 32.0f;
    M_Frames(1);
    CHECK(M_Ring()->origin.x == 22.0f);
    SpellCard_FixEffect(true);
    M_Frames(1);
    CHECK(M_Ring()->origin.x == 22.0f);
    M_TearDown();
}

// Translations

// Sets up as M_SetUp does, with names as the "spell_names" of the engine
// config.
static void M_SetUpTranslated(
    const char *const case_name, const char *const names)
{
    M_SetUp(case_name);
    char *const more = Str_Format("spell_names: %s", names);
    Th08Notes_Start(more);
    Mem_Free(more);
}

static void M_TearDownTranslated(void)
{
    M_TearDown();
    Th08Notes_Stop();
}

TEST(a_card_shows_its_translated_name_with_its_note)
{
    M_SetUpTranslated("translated_name", "{'10': 'Moon\\u0014A note'}");
    CHECK(!Th08Notes_Shows());
    M_Start();
    CHECK(Th08Notes_Shows());
    M_TearDownTranslated();
}

// The name that SpellCard::Start shows hides the note.
TEST(a_card_hides_the_shown_note)
{
    M_SetUpTranslated("name_hides_note", "{}");
    Note_Show(
        "\x14"
        "A note");
    CHECK(Th08Notes_Shows());
    M_Start();
    CHECK(!Th08Notes_Shows());
    M_TearDownTranslated();
}

// The name-only card of a resurrection is not a SpellCard::Start.
TEST(a_name_only_card_keeps_the_shown_note)
{
    M_SetUpTranslated("name_only_note", "{}");
    Note_Show(
        "\x14"
        "A note");
    SpellCard_StartNameOnly("Resurrection");
    CHECK(Th08Notes_Shows());
    M_TearDownTranslated();
}

// The score file keeps the original's name and comment of a translated
// card.
TEST(a_translated_card_saves_its_original_name_and_comment)
{
    M_SetUpTranslated("translated_saves_original", "{'10': 'Moon'}");
    SpellCard_Start(M_CARD, "Sign", 0, M_BONUS, &m_Enemy, "Comment", "", "");
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[M_CARD];
    CHECK_EQ_STR((const char *)card->name, "Sign");
    CHECK_EQ_STR((const char *)card->comment, "Comment");
    M_TearDownTranslated();
}
