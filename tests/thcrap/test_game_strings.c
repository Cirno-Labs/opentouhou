#include "tests/test.h"
#include "thcrap/game.h"

// The build gives the game's strings.h as TEST_STRINGS_HEADER and its table
// as TEST_GAME.
#include TEST_STRINGS_HEADER

#include <string.h>

#define M_NAME(id_, text_) #id_,

static const char *const m_Names[] = { STRINGS(M_NAME) };

static bool M_IsStringName(const char *const name)
{
    for (int32_t i = 0; i < STRING_COUNT; i++) {
        if (strcmp(m_Names[i], name) == 0) {
            return true;
        }
    }
    return false;
}

TEST(every_string_of_the_table_is_a_string_of_the_game)
{
    const THCRAP_GAME *const game = &TEST_GAME;
    for (int32_t i = 0; i < game->string_count; i++) {
        const THCRAP_STRING *const string = &game->strings[i];
        CHECK(M_IsStringName(string->name));
        CHECK(string->address != 0 || string->key != nullptr);
    }
}
