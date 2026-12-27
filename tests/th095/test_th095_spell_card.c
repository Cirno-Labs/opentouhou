#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game_time.h"
#include "th095/render.h"
#include "th095/spell_card.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

#define M_TEXT_SLOT 0

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

// Writes name with scripts 0 to last, each showing sprite 0 and holding.
static void M_WriteAnm(const char *const name, const int32_t last)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 128.0f, 16.0f);
    const uint32_t args[1] = { 0 };
    for (int32_t i = 0; i <= last; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteAnm("ascii.anm", 1);
    M_WriteAnm("text.anm", 30);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Log(Anm_Load(ASCII_SLOT, "ascii.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_TEXT_SLOT, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(SpellCard_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    SpellCard_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Chain_RunCalc();
    }
}

// Starts a card named "Card" with a caption at the play area's top middle.
static void M_Start(void)
{
    uint8_t encoded[SPELL_CARD_NAME_SIZE] = {};
    memcpy(encoded, "Card", 4);
    for (int32_t i = 0; i < SPELL_CARD_NAME_SIZE; i++) {
        encoded[i] ^= 0xaa;
    }
    const VEC3 at = { 224.0f, 16.0f, 0.0f };
    SpellCard_Start(encoded, at);
}

// Updates the manager's list and returns the VM that runs script of the
// ANM file in slot, or nullptr.
static const ANM_VM *M_Find(const int32_t slot, const int32_t script)
{
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file == slot && vm->script_index == script) {
                return vm;
            }
        }
    }
    return nullptr;
}

TEST(start_decodes_the_name_and_spawns_the_banner)
{
    M_Setup("start");
    M_Start();
    CHECK_EQ_STR(g_SpellCard->name, "Card");
    CHECK_EQ_INT(g_SpellCard->state, SPELL_CARD_ACTIVE);
    const ANM_VM *const bar = M_Find(ASCII_SLOT, 1);
    const ANM_VM *const caption = M_Find(M_TEXT_SLOT, 30);
    CHECK(bar != nullptr);
    CHECK(caption != nullptr && caption->pos_offset.x == 224.0f);
    M_Teardown();
}

// Aya stands at the top of the play area, where the banner dims.
TEST(the_banner_dims_over_aya)
{
    M_Setup("dims");
    M_Start();
    M_Run(1);
    const ANM_VM *const bar = M_Find(ASCII_SLOT, 1);
    const ANM_VM *const caption = M_Find(M_TEXT_SLOT, 30);
    CHECK(bar != nullptr && caption != nullptr);
    CHECK_EQ_INT((int)(bar->color >> 24), 0x40);
    CHECK_EQ_INT((int)(caption->color >> 24), 0x40);
    M_Teardown();
}

// The clears stop one calc later for each calc of a photo transition.
TEST(a_photo_transition_holds_the_card)
{
    M_Setup("transition");
    const uint32_t color = COLOR_ARGB(0xff, 0x10, 0x20, 0x30);
    Render_SetClearColor(color);
    M_Start();
    Anm_SetPhotoTransition(true);
    M_Run(1);
    Anm_SetPhotoTransition(false);
    M_Run(60);
    CHECK(Render_GetClearColor() == color);
    M_Run(1);
    CHECK(Render_GetClearColor() == 0);
    M_Teardown();
}

TEST(the_clears_stop_from_frame_60_until_the_card_ends)
{
    M_Setup("clears");
    const uint32_t color = COLOR_ARGB(0xff, 0x10, 0x20, 0x30);
    Render_SetClearColor(color);
    M_Start();
    M_Run(60);
    CHECK(Render_GetClearColor() == color);
    M_Run(1);
    CHECK(Render_GetClearColor() == 0);
    SpellCard_End();
    CHECK(Render_GetClearColor() == color);
    CHECK_EQ_INT(g_SpellCard->state, SPELL_CARD_FINISHING);
    M_Run(41);
    CHECK_EQ_INT(g_SpellCard->state, SPELL_CARD_FINISHING);
    M_Run(1);
    CHECK_EQ_INT(g_SpellCard->state, SPELL_CARD_INACTIVE);
    CHECK(Render_GetClearColor() == color);
    CHECK_EQ_STR(g_SpellCard->name, "Card");
    M_Teardown();
}
