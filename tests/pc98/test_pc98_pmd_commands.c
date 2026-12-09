#include "tests/test.h"

#include "core/base/arena.h"
#include "pc98/pmd.h"
#include "pc98/pmd/sequence.h"
#include "pc98/pmd/state.h"

#include <string.h>

typedef struct {
    uint16_t reg;
    uint8_t value;
} WRITE;

static WRITE m_Writes[128];
static size_t m_Count;

void PmdChip_Init(
    PMD_CHIP *const chip, const ALLOCATOR *const allocator,
    const OPNA_TIMER_CALLBACK callback, void *const context)
{
    memset(chip, 0, sizeof(*chip));
}

void PmdChip_Write(
    PMD_CHIP *const chip, const uint16_t reg, const uint8_t value)
{
    if (chip == nullptr) {
        return;
    }
    CHECK(m_Count < 128);
    m_Writes[m_Count++] = (WRITE) { reg, value };
    if (reg < 16) {
        chip->registers[reg] = value;
    }
}

void PmdChip_ReloadTimerB(PMD_CHIP *const chip, const uint64_t time)
{
}

void PmdChip_WritePercussion(
    PMD_CHIP *const chip, const uint8_t reg, const uint8_t value)
{
    if (reg == 6) {
        chip->last_noise = value;
    }
    PmdChip_Write(chip, reg, value);
}

static void M_Begin(PMD *const pmd, const PMD_BOARD board)
{
    memset(pmd, 0, sizeof(*pmd));
    pmd->board = board;
    g_PmdFmPart.init(&pmd->fm, &pmd->control, &pmd->chip, board);
    g_PmdSsgPart.init(&pmd->ssg, &pmd->control, &pmd->chip, board);
    PmdRhythm_Init(&pmd->rhythm, &pmd->chip, &pmd->control);
    pmd->timer_b = pmd->sequence.timer_b = 200;
    m_Count = 0;
}

static void M_Expect(const WRITE *const expected, const size_t count)
{
    CHECK_EQ_INT(m_Count, count);
    for (size_t i = 0; i < count && i < m_Count; i++) {
        CHECK_EQ_INT(m_Writes[i].reg, expected[i].reg);
        CHECK_EQ_INT(m_Writes[i].value, expected[i].value);
    }
}

TEST(fm_stop_completes_each_register_bank_before_the_next_then_releases_keys)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    g_PmdFmPart.stop(&pmd.fm);
    static const WRITE expected[] = {
        { 0x080, 255 }, { 0x081, 255 }, { 0x082, 255 }, { 0x084, 255 },
        { 0x085, 255 }, { 0x086, 255 }, { 0x088, 255 }, { 0x089, 255 },
        { 0x08a, 255 }, { 0x08c, 255 }, { 0x08d, 255 }, { 0x08e, 255 },
        { 0x180, 255 }, { 0x181, 255 }, { 0x182, 255 }, { 0x184, 255 },
        { 0x185, 255 }, { 0x186, 255 }, { 0x188, 255 }, { 0x189, 255 },
        { 0x18a, 255 }, { 0x18c, 255 }, { 0x18d, 255 }, { 0x18e, 255 },
        { 0x028, 0 },   { 0x028, 1 },   { 0x028, 2 },   { 0x028, 4 },
        { 0x028, 5 },   { 0x028, 6 },
    };
    M_Expect(expected, sizeof(expected) / sizeof(expected[0]));
}

TEST(fm_stop_keeps_the_effect_voice_in_both_board_profiles)
{
    PMD pmd;
    for (uint8_t board = 0; board < 3; board++) {
        M_Begin(&pmd, (PMD_BOARD)board);
        pmd.fm.effect_active = true;
        g_PmdFmPart.stop(&pmd.fm);
        const uint8_t count = board == PMD_BOARD_26 ? 2 : 5;
        CHECK_EQ_INT(m_Count, count * 5);
        for (size_t i = 0; i < m_Count; i++) {
            CHECK(m_Writes[i].reg != (board == PMD_BOARD_26 ? 0x82 : 0x182));
        }
    }
}

TEST(start_ports_writes_banked_pans_before_rhythm_and_timers)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    Pmd_StartPorts(&pmd);
    static const WRITE expected[] = {
        { 0x029, 0x83 }, { 0x006, 0 },    { 0x0b4, 0xc0 }, { 0x0b5, 0xc0 },
        { 0x0b6, 0xc0 }, { 0x1b4, 0xc0 }, { 0x1b5, 0xc0 }, { 0x1b6, 0xc0 },
        { 0x022, 0 },    { 0x010, 255 },  { 0x011, 48 },   { 0x025, 0 },
        { 0x024, 0 },    { 0x027, 0x3f },
    };
    M_Expect(expected, sizeof(expected) / sizeof(expected[0]));
}

TEST(start_ports_retains_noise_and_pan_borrowed_by_effects)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    pmd.ssg.effect_active = true;
    pmd.fm.effect_active = true;
    Pmd_StartPorts(&pmd);
    static const WRITE expected[] = {
        { 0x029, 0x83 }, { 0x0b4, 0xc0 }, { 0x0b5, 0xc0 }, { 0x0b6, 0xc0 },
        { 0x1b4, 0xc0 }, { 0x1b5, 0xc0 }, { 0x022, 0 },    { 0x010, 255 },
        { 0x011, 48 },   { 0x025, 0 },    { 0x024, 0 },    { 0x027, 0x3f },
    };
    M_Expect(expected, sizeof(expected) / sizeof(expected[0]));
}

TEST(rhythm_attenuation_commands_scale_absolute_volume_and_reset_the_offset)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    PmdRhythm_Reset(&pmd.rhythm);
    const uint8_t set[] = { 249, 2 };
    const uint8_t volume[] = { 20 };
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xc0, set)));
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xe8, volume)));
    CHECK_EQ_INT(pmd.rhythm.volume, 19);
    CHECK_EQ_INT(m_Writes[m_Count - 1].reg, 0x11);
    CHECK_EQ_INT(m_Writes[m_Count - 1].value, 19);
    const uint8_t reset[] = { 248, 0 };
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xc0, reset)));
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xe8, volume)));
    CHECK_EQ_INT(m_Writes[m_Count - 1].value, 20);
}

TEST(rhythm_attenuation_relative_commands_saturate_before_volume_scaling)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    const uint8_t set[] = { 249, 240 };
    const uint8_t up[] = { 248, 127 };
    const uint8_t down[] = { 248, 128 };
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xc0, set)));
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xc0, up)));
    CHECK_EQ_INT(pmd.rhythm.volume_down, 255);
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xc0, down)));
    CHECK_EQ_INT(pmd.rhythm.volume_down, 127);
    CHECK(Result_Ignore(PmdRhythm_RunCommand(&pmd.rhythm, 0xc0, down)));
    CHECK_EQ_INT(pmd.rhythm.volume_down, 0);
}

TEST(an_ssg_track_can_attenuate_the_later_rhythm_part)
{
    ARENA arena;
    Arena_Create(&arena, "PMD cross-part attenuation", 1024 * 1024);
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    PmdSequence_Init(&pmd, Arena_Allocator(&arena));
    uint8_t bytes[128] = { [27] = 0x80, [65] = 0xe8, [66] = 20, [67] = 0x80 };
    const uint8_t ssg[] = { 0xc0, 249, 2, 0x0f, 1, 0x80 };
    memcpy(bytes + 33, ssg, sizeof(ssg));
    PMD_SONG song = {
        .bytes = bytes,
        .size = sizeof(bytes),
        .command_end = 120,
    };
    for (uint8_t part = 0; part < PMD_TRACK_COUNT; part++) {
        song.tracks[part] = part == 6 ? 32 : part == 10 ? 64 : 26;
    }
    Pmd_SetSong(&pmd, &song);
    Pmd_Start(&pmd);
    m_Count = 0;
    CHECK(Result_Ignore(PmdSequence_Step(&pmd)));
    CHECK_EQ_INT(pmd.rhythm.volume_down, 2);
    CHECK_EQ_INT(pmd.rhythm.volume, 19);
    CHECK_EQ_INT(m_Writes[m_Count - 1].reg, 0x11);
    CHECK_EQ_INT(m_Writes[m_Count - 1].value, 19);
    Arena_Free(&arena);
}

TEST(ymf288_silences_six_fm_voices_without_opna_adpcm_control)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_86);
    Pmd_Silence(&pmd);
    CHECK_EQ_INT(m_Count, 33);
    CHECK_EQ_INT(m_Writes[31].reg, 0x110);
    CHECK_EQ_INT(m_Writes[31].value, 0x80);
    CHECK_EQ_INT(m_Writes[32].reg, 0x110);
    CHECK_EQ_INT(m_Writes[32].value, 0x18);
    M_Begin(&pmd, PMD_BOARD_YMF288);
    CHECK_EQ_INT(pmd.fm.channel_count, 6);
    Pmd_Silence(&pmd);
    CHECK_EQ_INT(m_Count, 31);
    CHECK_EQ_INT(m_Writes[30].reg, 7);
    CHECK_EQ_INT(m_Writes[30].value, 0xbf);
    for (size_t i = 0; i < m_Count; i++) {
        CHECK(m_Writes[i].reg != 0x110);
    }
}

TEST(ymf288_starts_both_fm_banks_and_hardware_rhythm)
{
    PMD pmd;
    M_Begin(&pmd, PMD_BOARD_YMF288);
    Pmd_StartPorts(&pmd);
    static const WRITE expected[] = {
        { 0x029, 0x83 }, { 0x006, 0 },    { 0x0b4, 0xc0 }, { 0x0b5, 0xc0 },
        { 0x0b6, 0xc0 }, { 0x1b4, 0xc0 }, { 0x1b5, 0xc0 }, { 0x1b6, 0xc0 },
        { 0x022, 0 },    { 0x010, 255 },  { 0x011, 48 },   { 0x025, 0 },
        { 0x024, 0 },    { 0x027, 0x3f },
    };
    M_Expect(expected, sizeof(expected) / sizeof(expected[0]));
}
