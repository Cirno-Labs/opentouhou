#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/data.h"
#include "th11/game_time.h"
#include "th11/random.h"

#include "core/archive.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx/texture.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_SLOT 2
#define M_STOP 63
#define M_LABEL 64
#define M_RETURN 81

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static ANM_BUILDER m_Builder;
static ANM_BUILDER_ANM *m_Anm;
static char *m_Directory;

static const int16_t m_ChildOpcodes[] = { 88, 90, 91, 92, 95, 96, 97 };

static void M_Begin(void)
{
    AnmBuilder_Init(&m_Builder);
    m_Anm = AnmBuilder_Add(&m_Builder, 256, 128, "@");
    AnmBuilder_AddSprite(m_Anm, 0, 16.0f, 32.0f, 48.0f, 64.0f);
    AnmBuilder_AddSprite(m_Anm, 1, 0.0f, 0.0f, 8.0f, 8.0f);
}

static int32_t M_Instr(
    const int32_t script, const int16_t opcode, const int16_t time,
    const uint16_t mask, const uint32_t a, const uint32_t b, const uint32_t c,
    const uint32_t d, const uint32_t e)
{
    const uint32_t args[5] = { a, b, c, d, e };
    return AnmBuilder_Instr(m_Anm, script, opcode, time, mask, args, 5);
}

static RESULT M_Load(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Random_Seed(4);
    Anm_Init(&g_HeapAllocator);
    Random_SeedEffects(7);
    return Anm_Load(M_SLOT, "test.anm");
}

static void M_End(void)
{
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(the_lists_step_their_vms_into_layers_and_remove_ended_ones)
{
    M_Begin();
    const int32_t s0 = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s0, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s0);
    const int32_t s1 = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(s1, 88, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s1, 1, 2, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s1);
    CHECK(Result_Log(M_Load("lists"), LOG_LEVEL_ERROR));
    const ANM_ID a = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID b = Anm_Spawn(ANM_SPAWN_PRIMARY_FRONT, M_SLOT, 0, 4);
    ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 1, 5);
    const ANM_ID ui = Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 0);
    CHECK(a != 0 && b == a + 1 && parent > b && ui > parent);
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    CHECK(Anm_GetLayer(4) == Anm_Find(b));
    CHECK(Anm_GetLayer(4)->next_in_layer == Anm_Find(a));
    CHECK(Anm_GetLayer(5) != nullptr);
    CHECK(Anm_GetLayer(ANM_LAYER_SECONDARY) == Anm_Find(ui));
    ANM_VM *const child = Anm_Find(parent)->next_child;
    CHECK(child != nullptr && child->layer == 5);
    const ANM_ID child_id = child->id;
    Anm_Remove(&parent);
    CHECK_EQ_INT(parent, 0);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(child_id) == nullptr);
    CHECK(Anm_GetLayer(5) == nullptr);
    M_End();
}

TEST(a_vm_lists_in_the_layer_that_its_step_moves_it_to)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 68, 1, 0, 6, 0, 0, 0, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("layer_move"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    CHECK_EQ_INT(Anm_Find(id)->layer, 4);
    Anm_UpdatePrimary();
    CHECK_EQ_INT(Anm_Find(id)->layer, 6);
    CHECK(Anm_GetLayer(6) == Anm_Find(id));
    CHECK(Anm_GetLayer(4) == nullptr);
    M_End();
}

TEST(an_interrupt_reaches_a_vm_and_its_children)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, M_LABEL, 0, 0, 4, 0, 0, 0, 0);
    M_Instr(s, 6, 0, 1, 10000, 7, 0, 0, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("interrupt_tree"), LOG_LEVEL_ERROR));
    const ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID child =
        Anm_SpawnChild(Anm_Find(parent), ANM_SPAWN_PRIMARY_BACK, 0);
    Anm_Interrupt(parent, 4);
    CHECK_EQ_INT(Anm_Find(parent)->pending_interrupt, 4);
    CHECK_EQ_INT(Anm_Find(child)->pending_interrupt, 4);
    CHECK_EQ_INT(Anm_Find(parent)->int_vars[0], 0);
    // A child passes it to no one, and stepping shows it at once.
    Anm_Find(parent)->pending_interrupt = 0;
    Anm_Find(child)->pending_interrupt = 0;
    Anm_InterruptNow(child, 4);
    CHECK_EQ_INT(Anm_Find(parent)->pending_interrupt, 0);
    CHECK_EQ_INT(Anm_Find(child)->int_vars[0], 7);
    Anm_InterruptNow(parent, 4);
    CHECK_EQ_INT(Anm_Find(parent)->int_vars[0], 7);
    Anm_Interrupt(0, 4);
    M_End();
}

TEST(placing_a_vm_moves_its_children_but_placing_a_child_moves_it_alone)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("place_at"), LOG_LEVEL_ERROR));
    const ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID child =
        Anm_SpawnChild(Anm_Find(parent), ANM_SPAWN_PRIMARY_BACK, 0);
    const VEC3 pos = { 10.0f, 20.0f, 0.0f };
    Anm_PlaceAt(Anm_Find(parent), pos);
    CHECK(Anm_Find(parent)->pos_offset.x == 10.0f);
    CHECK(Anm_Find(child)->pos_offset.y == 20.0f);
    CHECK(Anm_Find(parent)->pos.x == 0.0f);
    const VEC3 other = { 30.0f, 40.0f, 0.0f };
    Anm_PlaceAt(Anm_Find(child), other);
    CHECK(Anm_Find(child)->pos_offset.x == 30.0f);
    CHECK(Anm_Find(parent)->pos_offset.x == 10.0f);
    M_End();
}

static uint32_t M_F(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static int32_t m_BeforeX;
static int32_t m_AfterX;

static void M_BeforeStep(ANM_VM *const vm)
{
    m_BeforeX = (int32_t)vm->pos.x;
}

static int32_t M_AfterStep(ANM_VM *const vm)
{
    m_AfterX = (int32_t)vm->pos.x;
    return vm->int_vars[0];
}

TEST(renderer_and_execution_callbacks_run_on_opposite_sides_of_the_state_step)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 48, 1, 0, M_F(10.0f), M_F(20.0f), 0, 0, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("callbacks"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    ANM_VM *const vm = Anm_Find(id);
    vm->on_tick = M_BeforeStep;
    vm->on_update = M_AfterStep;
    m_BeforeX = -1;
    m_AfterX = -1;
    Anm_UpdatePrimary();
    CHECK_EQ_INT(m_BeforeX, 0);
    CHECK_EQ_INT(m_AfterX, 10);
    CHECK(Anm_Find(id) == vm);
    vm->int_vars[0] = 1;
    Anm_UpdatePrimary();
    CHECK(Anm_Find(id) == nullptr);
    CHECK(Anm_GetLayer(4) == nullptr);
    M_End();
}

TEST(secondary_vms_keep_layer_thirty_and_move_other_layers_to_twenty_nine)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("secondary_layers"), LOG_LEVEL_ERROR));
    const ANM_ID a = Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 30);
    const ANM_ID b = Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 28);
    const ANM_ID c = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 28);
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    CHECK(Anm_GetLayer(28) == Anm_Find(c));
    CHECK(Anm_GetLayer(29) == Anm_Find(b));
    CHECK(Anm_GetLayer(30) == Anm_Find(a));
    CHECK_EQ_INT(Anm_Find(b)->layer, 29);
    CHECK(Anm_GetLayer(31) == nullptr);
    M_End();
}

TEST(child_variants_preserve_relationship_and_explicit_offset_distinctions)
{
    for (size_t i = 0; i < sizeof(m_ChildOpcodes) / sizeof(m_ChildOpcodes[0]);
         i++) {
        M_Begin();
        const int32_t parent_script = AnmBuilder_BeginScript(m_Anm, 0);
        M_Instr(
            parent_script, m_ChildOpcodes[i], 1, 0, 1, M_F(12.0f), M_F(34.0f),
            0, 0);
        M_Instr(parent_script, 1, 100, 0, 0, 0, 0, 0, 0);
        AnmBuilder_End(m_Anm, parent_script);
        const int32_t child_script = AnmBuilder_BeginScript(m_Anm, 1);
        M_Instr(child_script, 1, 100, 0, 0, 0, 0, 0, 0);
        AnmBuilder_End(m_Anm, child_script);
        CHECK(Result_Log(M_Load("child_variants"), LOG_LEVEL_ERROR));
        ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
        ANM_VM *const vm = Anm_Find(parent);
        vm->pos = (VEC3) { 1.0f, 2.0f, 3.0f };
        vm->pos_offset = (VEC3) { 4.0f, 5.0f, 6.0f };
        CHECK(!Anm_Step(vm));
        const ANM_ID child_id = parent + 1;
        const ANM_VM *const child = Anm_Find(child_id);
        CHECK(child != nullptr);
        CHECK(child->origin.x == (m_ChildOpcodes[i] >= 96 ? 12.0f : 1.0f));
        CHECK(child->origin.y == (m_ChildOpcodes[i] >= 96 ? 34.0f : 2.0f));
        CHECK(child->origin.z == (m_ChildOpcodes[i] >= 96 ? 0.0f : 3.0f));
        CHECK(child->pos_offset.x == 4.0f && child->pos_offset.z == 6.0f);
        const bool linked = m_ChildOpcodes[i] != 95 && m_ChildOpcodes[i] != 97;
        CHECK(vm->next_child == (linked ? child : nullptr));
        Anm_Remove(&parent);
        CHECK(linked ? child->removing : !child->removing);
        M_End();
    }
}

TEST(freeing_a_file_marks_both_lists_before_the_next_update)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("free_file"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_SLOT + 1, "test.anm"), LOG_LEVEL_ERROR));
    const ANM_ID a = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID b = Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 29);
    const ANM_ID kept = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT + 1, 0, 4);
    Anm_Free(M_SLOT);
    CHECK(Anm_Find(a)->removing && Anm_Find(b)->removing);
    CHECK(!Anm_Find(kept)->removing);
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    CHECK(Anm_Find(a) == nullptr && Anm_Find(b) == nullptr);
    CHECK(Anm_GetLayer(4) == Anm_Find(kept));
    M_End();
}

TEST(the_pool_grows_past_4096_live_vms_and_reuses_a_freed_slot)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("pool_overflow"), LOG_LEVEL_ERROR));
    ANM_ID first = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
    ANM_VM *const initial = Anm_Find(first);
    ANM_ID last = first;
    for (int32_t i = 1; i <= ANM_POOL_SIZE; i++) {
        last = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
    }
    CHECK(Anm_Find(last) != nullptr && Anm_Find(last) != initial);
    Anm_Remove(&first);
    Anm_UpdatePrimary();
    bool reused = false;
    for (int32_t i = 0; i < ANM_POOL_SIZE && !reused; i++) {
        const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
        reused = Anm_Find(id) == initial;
    }
    CHECK(reused);
    M_End();
}

TEST(a_callback_exit_keeps_the_live_speed_until_the_next_external_speed_change)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("callback_speed"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    ANM_VM *const vm = Anm_Find(id);
    vm->full_speed = true;
    vm->on_update = M_AfterStep;
    vm->int_vars[0] = 1;
    GameTime_SlowDown(0.25f);
    CHECK(Anm_Step(vm));
    CHECK(GameTime_GetSpeed() == 1.0f);
    GameTime_SlowDown(0.5f);
    const ANM_ID next = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    CHECK(Anm_Find(next)->time.elapsed == 0.5f);
    CHECK(!Anm_Step(Anm_Find(next)));
    CHECK(Anm_Find(next)->time.elapsed == 1.0f);
    GameTime_Resume();
    CHECK(!Anm_Step(Anm_Find(next)));
    CHECK(Anm_Find(next)->time.elapsed == 2.0f);
    M_End();
}

TEST(a_full_speed_parent_spawns_its_child_at_full_speed_then_restores_slowdown)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 88, 1, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    const int32_t child_script = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(child_script, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, child_script);
    CHECK(Result_Log(M_Load("nested_speed"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    ANM_VM *const vm = Anm_Find(id);
    vm->full_speed = true;
    GameTime_SlowDown(0.25f);
    CHECK(!Anm_Step(vm));
    CHECK(vm->next_child != nullptr);
    CHECK(vm->next_child->time.elapsed == 1.0f);
    CHECK(GameTime_GetSpeed() == 0.25f);
    CHECK(!Anm_Step(vm->next_child));
    CHECK(vm->next_child->time.elapsed == 1.25f);
    M_End();
}

TEST(sprite_rebinding_keeps_both_file_lifetimes_on_both_lists)
{
    for (int32_t freed = M_SLOT; freed <= M_SLOT + 1; freed++) {
        M_Begin();
        const int32_t script = AnmBuilder_BeginScript(m_Anm, 0);
        M_Instr(script, 1, 100, 0, 0, 0, 0, 0, 0);
        AnmBuilder_End(m_Anm, script);
        CHECK(Result_Log(M_Load("rebound_lifetime"), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Anm_Load(M_SLOT + 1, "test.anm"), LOG_LEVEL_ERROR));
        const ANM_ID primary = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
        const ANM_ID secondary =
            Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 29);
        ANM_VM *const a = Anm_Find(primary);
        ANM_VM *const b = Anm_Find(secondary);
        ANM_SCRIPT *const script_storage = a->script;
        Anm_SetSpriteFrom(a, M_SLOT + 1, 0);
        Anm_SetSpriteFrom(b, M_SLOT + 1, 0);
        CHECK(a->script == script_storage && b->script == script_storage);
        Anm_Free(freed);
        CHECK(a->removing && b->removing);
        Anm_UpdatePrimary();
        Anm_UpdateSecondary();
        CHECK(Anm_Find(primary) == nullptr);
        CHECK(Anm_Find(secondary) == nullptr);
        M_End();
    }
}
