#include "tests/test.h"

#include "core/base/utils.h"
#include "pc98/zun/glyphs.h"

#include <string.h>

// The loader only reads its arguments, never the font.
static const char m_Rom;
#define M_ROM ((const FONT_ROM *)&m_Rom)

// Loads any character but 'X', with its CP932 bytes as the selector, and
// inks all but a space.
static RESULT M_Load(
    [[maybe_unused]] const FONT_ROM *const rom, const uint8_t lead,
    const uint8_t trail, const bool wide, GLYPH *const out)
{
    FAIL_IF(!wide && lead == 'X', "No cell");
    out->selector = wide ? (uint16_t)((lead << 8) | trail) : lead;
    out->rows[0] = !wide && lead == ' ' ? 0 : 0xffff;
    out->advance = wide ? 16 : 8;
    return OK;
}

TEST(characters_load_through_the_loader)
{
    GLYPH glyph;
    Glyphs_LoadCharacter(M_ROM, "A", 1, M_Load, &glyph);
    CHECK_EQ_INT(glyph.selector, 'A');
    CHECK_EQ_INT(glyph.advance, 8);
    Glyphs_LoadCharacter(M_ROM, "あ", 3, M_Load, &glyph);
    CHECK_EQ_INT(glyph.selector, 0x82a0);
    CHECK_EQ_INT(glyph.advance, 16);
    Glyphs_LoadCharacter(M_ROM, "ｱ", 3, M_Load, &glyph);
    CHECK_EQ_INT(glyph.advance, 8);
}

TEST(unloadable_characters_load_as_blank_fullwidth_spaces)
{
    static const char *const texts[] = {
        "X", // the font lacks it
        "😀", // CP932 lacks it
        "\x80", // a lone continuation byte
        "\xf8\x88\x80\x80\x80", // a five-byte sequence
        "AB", // two characters
    };
    for (size_t i = 0; i < ARRAY_SIZE(texts); i++) {
        GLYPH glyph;
        Glyphs_LoadCharacter(M_ROM, texts[i], strlen(texts[i]), M_Load, &glyph);
        CHECK_EQ_INT(glyph.selector, 0x2121);
        CHECK_EQ_INT(glyph.advance, 16);
        CHECK_EQ_INT(glyph.rows[0], 0);
    }
}

TEST(text_loads_a_glyph_per_character)
{
    const ALLOCATOR *const heap = &g_HeapAllocator;
    const char *const characters = "Aあ\xf8\x88\x80\x80\x80X";
    GLYPH_TEXT text;
    CHECK(
        Result_Ignore(Glyphs_LoadText(M_ROM, characters, M_Load, heap, &text)));
    CHECK_EQ_INT(text.count, 4);
    CHECK_EQ_INT(text.glyphs[0].selector, 'A');
    CHECK_EQ_INT(text.glyphs[1].selector, 0x82a0);
    CHECK_EQ_INT(text.glyphs[2].selector, 0x2121);
    CHECK_EQ_INT(text.glyphs[3].selector, 0x2121);
    Allocator_Free(heap, (void *)text.glyphs, text.count * sizeof(GLYPH));
    CHECK(Result_Ignore(Glyphs_LoadText(M_ROM, "", M_Load, heap, &text)));
    CHECK_EQ_INT(text.count, 0);
    CHECK(text.glyphs == nullptr);
    CHECK(!Result_Ignore(Glyphs_LoadText(nullptr, "A", M_Load, heap, &text)));
}

TEST(columns_count_eight_pixel_cells)
{
    const GLYPH glyphs[] = { { .advance = 8 }, { .advance = 16 } };
    const GLYPH_TEXT text = { glyphs, ARRAY_SIZE(glyphs) };
    CHECK_EQ_INT(Glyphs_Columns(&text), 3);
}

TEST(words_take_halfwidth_glyphs_with_ink)
{
    static const struct {
        const char *character;
        bool word;
    } cases[] = {
        { "A", true }, { "!", true },  { "7", true },
        { "ｱ", true }, { " ", false }, { "あ", false },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        GLYPH glyph;
        const char *const character = cases[i].character;
        Glyphs_LoadCharacter(
            M_ROM, character, strlen(character), M_Load, &glyph);
        int32_t width = 8;
        CHECK(Glyphs_ExtendWord(&width, &glyph) == cases[i].word);
        CHECK_EQ_INT(width, cases[i].word ? 16 : 8);
    }
}

TEST(a_word_that_crosses_the_edge_wraps_unless_it_is_longer_than_a_row)
{
    GLYPH space;
    Glyphs_LoadCharacter(M_ROM, " ", 1, M_Load, &space);
    CHECK(!Glyphs_ShouldWrapAfter(&space, 520, 40, 144, 560));
    CHECK(Glyphs_ShouldWrapAfter(&space, 528, 40, 144, 560));
    CHECK(Glyphs_ShouldWrapAfter(&space, 200, 416, 144, 560));
    CHECK(!Glyphs_ShouldWrapAfter(&space, 200, 424, 144, 560));
    CHECK(!Glyphs_ShouldWrapAfter(&space, 560, 40, 144, 560));
}

TEST(the_pen_does_not_wrap_inside_a_word)
{
    GLYPH glyph;
    Glyphs_LoadCharacter(M_ROM, "A", 1, M_Load, &glyph);
    CHECK(!Glyphs_ShouldWrapAfter(&glyph, 528, 40, 144, 560));
    Glyphs_LoadCharacter(M_ROM, "あ", 3, M_Load, &glyph);
    CHECK(Glyphs_ShouldWrapAfter(&glyph, 528, 40, 144, 560));
}
