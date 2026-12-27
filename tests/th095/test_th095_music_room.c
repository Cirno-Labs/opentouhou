#include "tests/test.h"
#include "th095/scenes/music_room.h"

#include "core/base/log.h"
#include "core/io/reader.h"

#include <string.h>

static MUSIC_ROOM_TUNE m_Tunes[MUSIC_ROOM_TUNE_COUNT];

static int32_t M_Parse(const char *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    int32_t count = -1;
    memset(m_Tunes, 0xcc, sizeof(m_Tunes));
    CHECK(Result_Log(
        MusicRoom_ReadComments(&reader, m_Tunes, &count), LOG_LEVEL_ERROR));
    return count;
}

TEST(a_tune_holds_a_path_a_title_and_eight_rows)
{
    const int32_t count = M_Parse(
        "# comment\r\n@bgm/th095_01.wav\r\nTitle\r\n1\r\n2\r\n3\r\n4\r\n5\r\n"
        "6\r\n7\r\n8\r\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].path, "bgm/th095_01.wav");
    CHECK_EQ_STR(m_Tunes[0].title, "Title");
    CHECK_EQ_STR(m_Tunes[0].comment[0], "1");
    CHECK_EQ_STR(m_Tunes[0].comment[7], "8");
}

TEST(blank_lines_do_not_count_and_an_at_sign_in_a_row_is_text)
{
    const int32_t count =
        M_Parse("junk\n@a.wav\n\nA\nx\n\n@y\n3\n4\n5\n6\n7\n8\n@b.wav\nB\n");
    CHECK_EQ_INT(count, 2);
    CHECK_EQ_STR(m_Tunes[0].title, "A");
    CHECK_EQ_STR(m_Tunes[0].comment[0], "x");
    CHECK_EQ_STR(m_Tunes[0].comment[1], "@y");
    CHECK_EQ_STR(m_Tunes[1].path, "b.wav");
    CHECK_EQ_STR(m_Tunes[1].title, "B");
}

TEST(a_tune_that_the_data_ends_in_counts_with_empty_fields)
{
    const int32_t count = M_Parse("@a.wav\nA\nx");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].title, "A");
    CHECK_EQ_STR(m_Tunes[0].comment[0], "");
}

TEST(fields_are_cut_and_tunes_stop_at_the_rows)
{
    char text[4096] = "@";
    memset(&text[1], 'p', 100);
    strcat(text, "\nT\n");
    for (int32_t i = 0; i < MUSIC_ROOM_TUNE_COUNT + 2; i++) {
        strcat(text, "@t.wav\nT\n1\n2\n3\n4\n5\n6\n7\n8\n");
    }
    const int32_t count = M_Parse(text);
    CHECK_EQ_INT(count, MUSIC_ROOM_TUNE_COUNT);
    CHECK_EQ_INT((int32_t)strlen(m_Tunes[0].path), MUSIC_ROOM_PATH_SIZE - 1);
    CHECK_EQ_STR(m_Tunes[0].comment[0], "@t.wav");
    CHECK_EQ_STR(m_Tunes[1].path, "t.wav");
}

TEST(titles_convert_from_cp932)
{
    const int32_t count = M_Parse("@a.wav\n\x93\x8c\x95\xfb\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].title, "東方");
}
