#include "tests/th02/fakes/saves.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

FAKE_SAVES fake_Saves;

void Saves_DefaultScores(HIGH_SCORES *scores)
{
    Fake_Called("Saves_DefaultScores");
}

RESULT Saves_ReadSection(READER *reader, HIGH_SCORE_SECTION *out)
{
    Fake_Called("Saves_ReadSection");
    return Fake_GetReturn("Saves_ReadSection", 0) != 0
        ? FAIL("Saves_ReadSection fake failure")
        : OK;
}

RESULT Saves_WriteSection(WRITER *writer, const HIGH_SCORE_SECTION *section)
{
    Fake_Called("Saves_WriteSection");
    return Fake_GetReturn("Saves_WriteSection", 0) != 0
        ? FAIL("Saves_WriteSection fake failure")
        : OK;
}

RESULT Saves_ReadScores(READER *reader, HIGH_SCORES *out)
{
    Fake_Called("Saves_ReadScores");
    return Fake_GetReturn("Saves_ReadScores", 0) != 0
        ? FAIL("Saves_ReadScores fake failure")
        : OK;
}

RESULT Saves_WriteScores(WRITER *writer, const HIGH_SCORES *scores)
{
    Fake_Called("Saves_WriteScores");
    return Fake_GetReturn("Saves_WriteScores", 0) != 0
        ? FAIL("Saves_WriteScores fake failure")
        : OK;
}

void Saves_GetClears(const HIGH_SCORES *scores, HIGH_SCORE_CLEARS *out)
{
    Fake_Called("Saves_GetClears");
    *out = fake_Saves.clears;
}

int8_t Saves_RecordClear(
    HIGH_SCORES *scores, uint8_t shot_type, bool extra, uint16_t continues_used)
{
    Fake_Called("Saves_RecordClear");
    return (int8_t)Fake_GetReturn("Saves_RecordClear", 0);
}

RESULT Saves_LoadScores(VFS *original_files, VFS *user_files, HIGH_SCORES *out)
{
    Fake_Called("Saves_LoadScores");
    return Fake_GetReturn("Saves_LoadScores", 0) != 0
        ? FAIL("Saves_LoadScores fake failure")
        : OK;
}

RESULT Saves_SaveScores(VFS *user_files, const HIGH_SCORES *scores)
{
    Fake_Called("Saves_SaveScores");
    fake_Saves.written = *scores;
    return Fake_GetReturn("Saves_SaveScores", 0) != 0
        ? FAIL("Saves_SaveScores fake failure")
        : OK;
}

RESULT Saves_ReadSettings(READER *reader, TH02_SETTINGS *out)
{
    Fake_Called("Saves_ReadSettings");
    return Fake_GetReturn("Saves_ReadSettings", 0) != 0
        ? FAIL("Saves_ReadSettings fake failure")
        : OK;
}

RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, TH02_SETTINGS *settings)
{
    Fake_Called("Saves_ImportSettings");
    return Fake_GetReturn("Saves_ImportSettings", 0) != 0
        ? FAIL("Saves_ImportSettings fake failure")
        : OK;
}
