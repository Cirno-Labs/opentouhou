#include "tests/test.h"
#include "thcrap/game.h"

#include <stdint.h>
#include <string.h>

// The build gives the game's table as TEST_GAME and embeds the game's
// strings.txt.
extern const uint8_t g_TestStringsFile[];
extern const size_t g_TestStringsFileSize;

// Returns whether a line of strings.txt starts with name and a tab.
static bool M_IsStringName(const char *const name)
{
    const char *const text = (const char *)g_TestStringsFile;
    const size_t length = strlen(name);
    size_t line = 0;
    while (line < g_TestStringsFileSize) {
        const char *const end =
            memchr(text + line, '\n', g_TestStringsFileSize - line);
        const size_t next =
            end ? (size_t)(end - text) + 1 : g_TestStringsFileSize;
        const bool fits = next - line > length;
        if (fits && memcmp(text + line, name, length) == 0
            && text[line + length] == '\t') {
            return true;
        }
        line = next;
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
