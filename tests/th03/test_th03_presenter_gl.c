#include "tests/test.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "pc98/present.h"
#include "pc98/zun/palette.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

static void M_Present(void)
{
    const PRESENT_SCANOUT text = g_Text->visible ? Text_Scanout : nullptr;
    Present_Draw(Video_Scanout, g_Video->palette, text);
}

static SDL_Window *m_Window;
static SDL_GLContext m_Context;

static RESULT M_Init(void)
{
    if (m_Context != nullptr) {
        return OK;
    }
    FAIL_IF(!SDL_Init(SDL_INIT_VIDEO), "%s", SDL_GetError());
    const bool es = getenv("TEST_GFX_ES") != nullptr;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_PROFILE_MASK,
        es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    m_Window = SDL_CreateWindow(
        "TH03 presenter tests", VIDEO_WIDTH, VIDEO_HEIGHT,
        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    FAIL_IF(m_Window == nullptr, "%s", SDL_GetError());
    m_Context = SDL_GL_CreateContext(m_Window);
    FAIL_IF(m_Context == nullptr, "%s", SDL_GetError());
    return Gfx_Init(m_Window, VIDEO_WIDTH, VIDEO_HEIGHT);
}

__attribute__((destructor)) static void M_Shutdown(void)
{
    if (m_Context != nullptr) {
        Gfx_Shutdown();
        SDL_GL_DestroyContext(m_Context);
    }
    SDL_DestroyWindow(m_Window);
    SDL_Quit();
}

static void M_Pages(void)
{
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            Video_WritePixel(
                i, 0, (uint8_t)((i / 16 + i / 640 + page * 5) % 16));
        }
    }
    for (uint8_t color = 0; color < 16; color++) {
        Video_SetDac(color, color, color ^ 5, 15 - color);
    }
}

static void M_Text(void)
{
    Text_InitRam();
    Text_Clear(TEXT_BLACK | TEXT_REVERSE);
    Text_FillAttributes(2, 1, 37, 24, TEXT_WHITE);
    Text_FillAttributes(42, 1, 77, 24, TEXT_WHITE);
    TEXT_GLYPH glyph = { .advance = 16 };
    for (size_t y = 0; y < 16; y++) {
        glyph.rows[y] = 0x4081;
    }
    Text_PutGlyph(4, 2, &glyph, TEXT_RED);
    Text_FillAttributes(5, 2, 5, 2, TEXT_CYAN);
    glyph.advance = 8;
    for (size_t y = 0; y < 16; y++) {
        glyph.rows[y] = 0xff00;
    }
    Text_PutGlyph(79, 24, &glyph, TEXT_RED | TEXT_BLINK);
}

static GFX_COLOR M_Expected(const size_t x, const size_t y)
{
    const size_t row = g_Video->mode == VIDEO_200_LINES ? y / 2 : y;
    const size_t offset = row * 640 + x;
    const size_t index =
        (offset / 16 + offset / 640 + g_Video->visible_page * 5) % 16;
    const GFX_COLOR graphics = g_Video->palette[index];
    if (!g_Text->visible) {
        return graphics;
    }
    if (x >= 632 && y >= 384) {
        return g_Text->blink_frame >= 32 //
            ? (GFX_COLOR) { 255, 0, 0, 255 }
            : graphics;
    }
    if (y < 16 || x < 16 || (x >= 304 && x < 336) || x >= 624) {
        return (GFX_COLOR) { 0, 0, 0, 255 };
    }
    if (y >= 32 && y < 48) {
        if (x == 33) {
            return (GFX_COLOR) { 255, 0, 0, 255 };
        }
        if (x == 40 || x == 47) {
            return (GFX_COLOR) { 0, 255, 255, 255 };
        }
    }
    return graphics;
}

static void M_Check(const IMAGE *const image)
{
    CHECK_EQ_INT(image->width, VIDEO_WIDTH);
    CHECK_EQ_INT(image->height, VIDEO_HEIGHT);
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        for (size_t x = 0; x < VIDEO_WIDTH; x++) {
            const GFX_COLOR expected = M_Expected(x, y);
            const uint8_t *const actual =
                image->pixels + (y * VIDEO_WIDTH + x) * 4;
            if (actual[0] != expected.red || actual[1] != expected.green
                || actual[2] != expected.blue || actual[3] != expected.alpha) {
                TEST_FAIL(
                    "pixel (%zu,%zu): expected %u,%u,%u,%u; got %u,%u,%u,%u", x,
                    y, expected.red, expected.green, expected.blue,
                    expected.alpha, actual[0], actual[1], actual[2], actual[3]);
                return;
            }
        }
    }
}

TEST(presents_pages_modes_palette_and_digital_text_without_advancing_state)
{
    if (!Result_Log(M_Init(), LOG_LEVEL_ERROR)) {
        TEST_FAIL("Cannot initialize OpenGL test context");
        return;
    }
    ARENA arena;
    Arena_Init(&arena, "TH03 presenter test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Palette_Init(Video_SetDac);
    M_Pages();
    M_Text();
    CHECK(Result_Ignore(Present_Init()));
    for (size_t edge = 0; edge < 2; edge++) {
        for (size_t visibility = 0; visibility < 2; visibility++) {
            Text_SetVisible(visibility != 0);
            for (int mode = VIDEO_400_LINES; mode <= VIDEO_200_LINES; mode++) {
                Video_SetMode(mode);
                for (uint8_t page = 0; page < 2; page++) {
                    Video_ShowPage(page);
                    Video_AccessPage(page ^ 1);
                    Video_SetDac(7, edge + page, 15 - mode, 3 + page);
                    const VIDEO video = *g_Video;
                    const TEXT_DISPLAY text = *g_Text;
                    const PALETTE_STATE palette = *g_Palette;
                    for (size_t repeat = 0; repeat < 2; repeat++) {
                        Gfx_BeginTick((GFX_COLOR) { 255, 0, 255, 255 });
                        M_Present();
                        Gfx_EndTick();
                        IMAGE image;
                        CHECK(Result_Ignore(
                            Gfx_ReadScreen(&g_HeapAllocator, &image)));
                        M_Check(&image);
                        Image_Free(&image);
                    }
                    CHECK(memcmp(g_Video, &video, sizeof(video)) == 0);
                    CHECK(memcmp(g_Text, &text, sizeof(text)) == 0);
                    CHECK(memcmp(g_Palette, &palette, sizeof(palette)) == 0);
                }
            }
        }
        for (size_t i = 0; i < 32; i++) {
            Text_AdvanceBlink();
        }
    }
    const GFX_OUTPUT output = { .width = VIDEO_WIDTH, .height = VIDEO_HEIGHT };
    for (size_t interpolate = 0; interpolate < 2; interpolate++) {
        CHECK(Result_Ignore(Gfx_Present(interpolate != 0, 0.5f, &output)));
        IMAGE image;
        CHECK(Result_Ignore(Gfx_ReadOutput(&g_HeapAllocator, &image)));
        M_Check(&image);
        Image_Free(&image);
    }
    for (size_t page = 0; page < 2; page++) {
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(
                g_Video->pages[page][i], (i / 16 + i / 640 + page * 5) % 16);
        }
    }
    Present_Shutdown();
    Present_Shutdown();
    Arena_Free(&arena);
}
