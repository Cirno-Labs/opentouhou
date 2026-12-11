#include "tests/test.h"
#include "th05/enemy_pool.h"
#include "th05/stage.h"

static const uint8_t m_Code[] = { 0 };
static const STAGE_SPAWN m_Spawns[] = {
    { .script = 0, .x = 100, .y = 200, .item = 0xff },
    { .script = 0, .x = 300, .y = 400, .item = 0xfe, .subtype = 3 },
    { .script = 0, .x = 500, .y = 600, .item = 1 },
};

static const STAGE_WAVE m_Waves[] = {
    { .frame = 10, .first_spawn = 0, .spawn_count = 1 },
    { .frame = 10, .first_spawn = 1, .spawn_count = 1 },
    { .frame = 5, .first_spawn = 2, .spawn_count = 1 },
};

static const STAGE_SCRIPT m_Script = {
    .scripts = { { .bytes = m_Code, .size = 1, .offset = 0x100 } },
    .script_count = 1,
    .waves = m_Waves,
    .wave_count = 3,
    .spawns = m_Spawns,
    .spawn_count = 3,
};

static const STAGE_SCRIPT *m_Binding;
static unsigned m_Binds;
static unsigned m_Adds;
static uint8_t m_Item;
static uint8_t m_Subtype;
static MATH16_VECTOR m_Origin;

void EnemyPool_StartStage(const STAGE_SCRIPT *const script)
{
    m_Binding = script;
    m_Binds++;
}

void EnemyPool_Add(
    const uint8_t script, const MATH16_VECTOR origin, const uint8_t item,
    const uint8_t subtype)
{
    CHECK_EQ_INT(script, 0);
    m_Adds++;
    m_Origin = origin;
    m_Item = item;
    m_Subtype = subtype;
}

TEST(schedule_keeps_equal_and_past_waves_and_midboss_consumption)
{
    m_Adds = m_Binds = 0;
    CHECK(Result_Ignore(Stage_Begin(&m_Script)));
    CHECK(m_Binding == &m_Script);
    CHECK_EQ_INT(m_Binds, 1);
    Stage_Update(9, false);
    CHECK_EQ_INT(m_Adds, 0);
    Stage_Update(10, false);
    CHECK_EQ_INT(m_Adds, 1);
    CHECK_EQ_INT(m_Origin.x, 100);
    CHECK_EQ_INT(m_Item, 0xff);
    Stage_Update(11, false);
    CHECK_EQ_INT(m_Adds, 1);
    Stage_Update(10, false);
    CHECK_EQ_INT(m_Adds, 2);
    CHECK_EQ_INT(m_Item, 0xfe);
    CHECK_EQ_INT(m_Subtype, 3);
    Stage_End();
    m_Adds = 0;
    CHECK(Result_Ignore(Stage_Begin(&m_Script)));
    Stage_Update(10, false);
    Stage_Update(10, true);
    CHECK_EQ_INT(m_Adds, 1);
    Stage_Update(11, false);
    CHECK_EQ_INT(m_Adds, 1);
    Stage_Update(5, false);
    CHECK_EQ_INT(m_Adds, 2);
    CHECK_EQ_INT(m_Origin.x, 500);
    Stage_Update(5, false);
    CHECK_EQ_INT(m_Adds, 2);
    Stage_End();
}

TEST(schedule_ends_after_its_last_wave)
{
    m_Adds = 0;
    CHECK(Result_Ignore(Stage_Begin(&m_Script)));
    CHECK(Stage_IsActive());
    Stage_Update(10, false);
    Stage_Update(10, false);
    CHECK(Stage_IsActive());
    Stage_Update(5, true);
    CHECK(!Stage_IsActive());
    Stage_Update(10, false);
    CHECK_EQ_INT(m_Adds, 2);
    Stage_End();
}

TEST(stop_preserves_binding_and_validation_never_rebinds_enemies_on_failure)
{
    m_Adds = m_Binds = 0;
    CHECK(Result_Ignore(Stage_Begin(&m_Script)));
    Stage_Stop();
    CHECK(!Stage_IsActive());
    Stage_Update(10, false);
    CHECK_EQ_INT(m_Adds, 0);
    STAGE_SCRIPT empty = m_Script;
    empty.wave_count = 0;
    CHECK(!Result_Ignore(Stage_Begin(&empty)));
    CHECK_EQ_INT(m_Binds, 1);
    STAGE_SPAWN invalid_spawns[3];
    memcpy(invalid_spawns, m_Spawns, sizeof(invalid_spawns));
    invalid_spawns[1].item = 0xfd;
    STAGE_SCRIPT invalid = m_Script;
    invalid.spawns = invalid_spawns;
    CHECK(!Result_Ignore(Stage_Begin(&invalid)));
    CHECK_EQ_INT(m_Binds, 1);
    CHECK(m_Binding == &m_Script);
    Stage_End();
    Stage_End();
}
