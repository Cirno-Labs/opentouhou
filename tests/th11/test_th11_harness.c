#include "replay/harness/script.h"
#include "replay/harness/state.h"
#include "replay/th11/harness.h"
#include "replay/th11/native_state.h"
#include "tests/test.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/random.h"

#include <string.h>

static const int32_t m_LoadingCalcs[] = { 0, 7, 100 };
static int32_t m_ButtonReads;

static uint32_t M_ReadButtons(void)
{
    m_ButtonReads++;
    return BUTTONS_MASK_down;
}

static bool M_Read(const char *const text, SCRIPT *const parsed)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    const bool read =
        Result_Ignore(Script_Read(&reader, &g_Th11Harness, parsed));
    Reader_Close(&reader);
    return read;
}

TEST(script_seeds_and_full_width_input)
{
    SCRIPT parsed = {};
    CHECK(M_Read(
        "frames 8\nstart rng_seed 65537\n"
        "start effect_rng_seed 4294967295\ninput 0 cycle_window_size+confirm\n",
        &parsed));
    const TH11_START start =
        Th11_Start(parsed.starts.items, (size_t)parsed.starts.count);
    CHECK_EQ_INT(start.rng_seed, 1);
    CHECK_EQ_INT(start.effect_rng_seed, 65535);
    CHECK_EQ_INT(Script_Buttons(&parsed, 0), 0x00880000);
    Script_Free(&parsed);
    const TH11_START none = Th11_Start(nullptr, 0);
    CHECK_EQ_INT(none.rng_seed, 0);
    CHECK_EQ_INT(none.effect_rng_seed, 0);
}

TEST(observed_state_is_not_a_start_or_fake_title)
{
    SCRIPT parsed = {};
    CHECK(!M_Read("frames 1\nstart rng_generated 4\ninput 0 none\n", &parsed));
    Script_Free(&parsed);
    CHECK_EQ_INT(g_Th11Harness.column_count, 6);
    CHECK_EQ_INT(g_Th11Harness.columns_version, 1);
    CHECK_EQ_INT(g_Th11Harness.binding_count, 25);
    CHECK(
        strcmp(g_Th11Harness.columns[TH11_COLUMN_buttons].name, "buttons")
        == 0);
    CHECK_EQ_INT(g_Th11Harness.columns[TH11_COLUMN_buttons].kind, COLUMN_U32);
    CHECK_EQ_INT(
        g_Th11Harness.columns[TH11_COLUMN_game_speed].kind, COLUMN_F32);
}

TEST(native_sample_reads_input_game_speed_and_rng)
{
    const BUTTONS_SAMPLE input = Buttons_DecodeWord(0x00880001);
    Buttons_Latch(&input);
    Buttons_Update();
    GameTime_SlowDown(0.375f);
    Random_Seed(0xffff);
    Random_SeedEffects(0x1234);
    Random_U32();
    uint32_t row[TH11_COLUMN_COUNT];
    memset(row, 0xcc, sizeof(row));
    Th11Native_Sample(nullptr, row);
    CHECK_EQ_INT(row[TH11_COLUMN_buttons], 0x00880001);
    CHECK_EQ_INT(row[TH11_COLUMN_game_speed], State_F32(0.375f));
    CHECK_EQ_INT(row[TH11_COLUMN_rng_seed], g_Random->seed);
    CHECK_EQ_INT(row[TH11_COLUMN_rng_generated], 2);
    CHECK_EQ_INT(row[TH11_COLUMN_effect_rng_seed], 0x1234);
    CHECK_EQ_INT(row[TH11_COLUMN_effect_rng_generated], 0);
    GameTime_Resume();
}

TEST(loading_neither_reads_case_input_nor_ages_its_first_press)
{
    for (size_t trial = 0;
         trial < sizeof(m_LoadingCalcs) / sizeof(m_LoadingCalcs[0]); trial++) {
        m_ButtonReads = 0;
        Buttons_Latch(&(BUTTONS_SAMPLE) {});
        Buttons_Update();
        Buttons_Update();
        for (int32_t calc = 0; calc < m_LoadingCalcs[trial]; calc++) {
            const uint32_t word = Th11_ReadButtons(false, M_ReadButtons);
            const BUTTONS_SAMPLE input = Buttons_DecodeWord(word);
            Buttons_Latch(&input);
            Buttons_Update();
        }
        CHECK_EQ_INT(m_ButtonReads, 0);
        const uint32_t word = Th11_ReadButtons(true, M_ReadButtons);
        const BUTTONS_SAMPLE input = Buttons_DecodeWord(word);
        Buttons_Latch(&input);
        Buttons_Update();
        CHECK_EQ_INT(m_ButtonReads, 1);
        CHECK_EQ_INT(g_Buttons->word, BUTTONS_MASK_down);
        CHECK_EQ_INT(g_Buttons->pressed, BUTTONS_MASK_down);
        CHECK_EQ_INT(g_Buttons->held_frames[5], 1);
        CHECK_EQ_INT(g_Buttons->repeated, 0);
        for (int32_t calc = 1; calc < 26; calc++) {
            Buttons_Update();
        }
        CHECK_EQ_INT(g_Buttons->repeated, BUTTONS_MASK_down);
        CHECK_EQ_INT(g_Buttons->held_frames[5], 18);
    }
}

TEST(raw_digit_script_bits_do_not_enter_the_physical_word)
{
    SCRIPT parsed = {};
    CHECK(M_Read("frames 1\ninput 0 digit_1+digit_9+shoot\n", &parsed));
    const BUTTONS_SAMPLE sample =
        Buttons_DecodeWord(Script_Buttons(&parsed, 0));
    CHECK(sample.digit_1 && sample.digit_9);
    CHECK_EQ_INT(Buttons_EncodeWord(&sample), BUTTONS_MASK_shoot);
    Buttons_Latch(&sample);
    CHECK_EQ_INT(Buttons_GetDigit(), 1);
    Script_Free(&parsed);
}
