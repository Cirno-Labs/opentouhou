#include "tests/test.h"
#include "th05/beeper.h"

#include "core/base/utils.h"

#include <string.h>

static const char m_BrokenBytes[] = "440 0 880 0 ";

static RESULT M_Read(const char *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    const RESULT result = Beeper_Read(&reader);
    Reader_Close(&reader);
    return result;
}

static RESULT M_ReadBroken(
    void *const source, const size_t offset, void *const out, const size_t size)
{
    FAIL_IF(offset + size > 7, "Synthetic EFS source failure");
    memcpy(out, m_BrokenBytes + offset, size);
    return OK;
}

static void M_CloseBroken(void *const source)
{
}

static const READER_SOURCE_FUNCS m_BrokenSource = {
    .read_at = M_ReadBroken,
    .close = M_CloseBroken,
};

TEST(reader_failure_keeps_effects_completed_before_the_failure)
{
    Beeper_Init(false);
    READER reader;
    Reader_OpenSource(&reader, &m_BrokenSource, nullptr, 12, nullptr);
    CHECK(!Result_Ignore(Beeper_Read(&reader)));
    CHECK(Reader_Failed(&reader));
    Reader_Close(&reader);
    CHECK(Result_Ignore(Beeper_Play(1)));
    CHECK(!Result_Ignore(Beeper_Play(2)));
    Beeper_Shutdown();
}

TEST(partial_reads_append_and_ff_discards_an_unterminated_number)
{
    Beeper_Init(false);
    CHECK(!Result_Ignore(M_Read("440 0")));
    CHECK(!Result_Ignore(Beeper_Play(1)));
    CHECK(Result_Ignore(M_Read("880 0 ")));
    CHECK(Result_Ignore(Beeper_Play(1)));
    CHECK(!Result_Ignore(Beeper_Play(2)));
    CHECK(Result_Ignore(M_Read("220 0 ")));
    CHECK(Result_Ignore(Beeper_Play(2)));
    CHECK(!Result_Ignore(Beeper_Play(0)));
    CHECK(!Result_Ignore(Beeper_Play(-1)));
    const uint8_t bytes[] = {
        '4', '4', '0', ' ', '0', ' ', 255, '8', '8', '0', ' ', '0', ' ',
    };
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(Result_Ignore(Beeper_Read(&reader)));
    Reader_Close(&reader);
    CHECK(Result_Ignore(Beeper_Play(3)));
    CHECK(!Result_Ignore(Beeper_Play(4)));
    Beeper_Shutdown();
}

TEST(word_wrapping_and_consumed_comment_delimiters)
{
    int16_t expected[1000];
    int16_t wrapped[1000];
    Beeper_Init(false);
    CHECK(Result_Ignore(M_Read("440 880 0 ")));
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(expected, ARRAY_SIZE(expected));
    Beeper_Shutdown();
    Beeper_Init(false);
    CHECK(Result_Ignore(M_Read("65976;880 0 ")));
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(wrapped, ARRAY_SIZE(wrapped));
    CHECK(memcmp(expected, wrapped, sizeof(expected)) == 0);
    Beeper_Shutdown();
    Beeper_Init(false);
    CHECK(Result_Ignore(M_Read("; ignored 880 0\n440 0 ")));
    CHECK(!Result_Ignore(Beeper_Play(2)));
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(wrapped, ARRAY_SIZE(wrapped));
    for (size_t i = 0; i < 192; i++) {
        CHECK_EQ_INT(wrapped[i], 0);
    }
    CHECK_EQ_INT(wrapped[192], 8192);
    CHECK(wrapped[383] != 0);
    for (size_t i = 384; i < ARRAY_SIZE(wrapped); i++) {
        CHECK_EQ_INT(wrapped[i], 0);
    }
    Beeper_Shutdown();
}

TEST(bank_capacity_and_automatic_256_word_terminator)
{
    Beeper_Init(false);
    CHECK(Result_Ignore(M_Read("0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 ")));
    CHECK(!Result_Ignore(M_Read("440 0 ")));
    CHECK(Result_Ignore(Beeper_Play(16)));
    CHECK(!Result_Ignore(Beeper_Play(17)));
    Beeper_Shutdown();
    Beeper_Init(false);
    char text[1025];
    for (size_t i = 0; i < 256; i++) {
        memcpy(text + i * 4, "440 ", 4);
    }
    text[1024] = 0;
    CHECK(Result_Ignore(M_Read(text)));
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(nullptr, 60000);
    int16_t samples[256];
    Beeper_Render(samples, ARRAY_SIZE(samples));
    CHECK(samples[0] != 0);
    Beeper_Render(nullptr, 5000);
    Beeper_Render(samples, ARRAY_SIZE(samples));
    for (size_t i = 0; i < ARRAY_SIZE(samples); i++) {
        CHECK_EQ_INT(samples[i], 0);
    }
    Beeper_Shutdown();
}

TEST(rejected_play_keeps_audible_state_and_retrigger_keeps_irq_phase)
{
    int16_t expected[200];
    int16_t actual[200];
    Beeper_Init(false);
    CHECK(Result_Ignore(M_Read("440 880 0 ")));
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(nullptr, 300);
    Beeper_Render(expected, ARRAY_SIZE(expected));
    Beeper_Shutdown();
    Beeper_Init(false);
    CHECK(Result_Ignore(M_Read("440 880 0 ")));
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(nullptr, 300);
    CHECK(!Result_Ignore(Beeper_Play(0)));
    CHECK(!Result_Ignore(Beeper_Play(-1)));
    CHECK(!Result_Ignore(Beeper_Play(2)));
    Beeper_Render(actual, ARRAY_SIZE(actual));
    CHECK(memcmp(expected, actual, sizeof(expected)) == 0);
    CHECK(Result_Ignore(Beeper_Play(1)));
    Beeper_Render(actual, ARRAY_SIZE(actual));
    for (size_t i = 0; i < 76; i++) {
        CHECK_EQ_INT(actual[i], 0);
    }
    CHECK_EQ_INT(actual[76], 8192);
    Beeper_Shutdown();
}

TEST(render_partition_and_discard_preserve_both_clock_models)
{
    for (size_t clock8 = 0; clock8 < 2; clock8++) {
        int16_t whole[4096];
        int16_t split[4096];
        Beeper_Init(clock8 != 0);
        CHECK(Result_Ignore(M_Read("37 440 441 997 65535 0 ")));
        CHECK(Result_Ignore(Beeper_Play(1)));
        Beeper_Render(whole, ARRAY_SIZE(whole));
        Beeper_Shutdown();
        Beeper_Init(clock8 != 0);
        CHECK(Result_Ignore(M_Read("37 440 441 997 65535 0 ")));
        CHECK(Result_Ignore(Beeper_Play(1)));
        size_t at = 0;
        while (at < ARRAY_SIZE(split)) {
            const size_t count = MIN(137, ARRAY_SIZE(split) - at);
            Beeper_Render(split + at, count);
            at += count;
        }
        CHECK(memcmp(whole, split, sizeof(whole)) == 0);
        Beeper_Shutdown();
        Beeper_Init(clock8 != 0);
        CHECK(Result_Ignore(M_Read("37 440 441 997 65535 0 ")));
        CHECK(Result_Ignore(Beeper_Play(1)));
        Beeper_Render(nullptr, 500);
        Beeper_Render(split + 500, ARRAY_SIZE(split) - 500);
        CHECK(
            memcmp(
                whole + 500, split + 500, sizeof(whole) - 500 * sizeof(*whole))
            == 0);
        Beeper_Shutdown();
    }
}
