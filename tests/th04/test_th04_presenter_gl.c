#include "tests/test.h"
#include "th04/display/text.h"
#include "th04/display/video.h"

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
    Present_Draw(Video_Scanout, text);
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
        "TH04 presenter tests", VIDEO_WIDTH, VIDEO_HEIGHT,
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

static void M_Check(const IMAGE *const image)
{
    CHECK_EQ_INT(image->width, VIDEO_WIDTH);
    CHECK_EQ_INT(image->height, VIDEO_HEIGHT);
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        for (size_t x = 0; x < VIDEO_WIDTH; x++) {
            const size_t source = g_Video->scroll == 400
                ? (VIDEO_VISIBLE_SIZE + y * VIDEO_WIDTH + x) % VIDEO_PAGE_SIZE
                : ((y + g_Video->scroll) % 400) * VIDEO_WIDTH + x;
            const size_t index =
                (source / 16 + source / 640 + g_Video->visible_page * 5) % 16;
            GFX_COLOR expected = g_Video->palette[index];
            if (g_Text->visible) {
                if (y >= 32 && y < 48 && x == 32) {
                    expected = (GFX_COLOR) { 255, 0, 0, 255 };
                } else if (y >= 32 && y < 48 && x == 47) {
                    expected = (GFX_COLOR) { 0, 255, 255, 255 };
                } else if (
                    y >= 384 && (x == 624 || x == 639)
                    && g_Text->blink_frame >= 32) {
                    expected = (GFX_COLOR) { 255, 0, 0, 255 };
                }
            }
            const uint8_t *const actual =
                image->pixels + (y * VIDEO_WIDTH + x) * 4;
            if (actual[0] != expected.red || actual[1] != expected.green
                || actual[2] != expected.blue || actual[3] != expected.alpha) {
                TEST_FAIL("Pixel mismatch at (%zu,%zu)", x, y);
                return;
            }
        }
    }
}

TEST(presents_scrolled_pages_and_digital_text_without_mutating_simulation)
{
    if (!Result_Log(M_Init(), LOG_LEVEL_ERROR)) {
        TEST_FAIL("Cannot initialize OpenGL test context");
        return;
    }
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    M_Pages();
    Text_InitRam();
    TEXT_GLYPH *const gaiji = Mem_AllocZ(256 * sizeof(*gaiji));
    for (size_t y = 0; y < 16; y++) {
        gaiji[1].rows[y] = 0x8001;
    }
    Text_SetFont(nullptr);
    Text_SetGaiji(gaiji);
    Text_PutGaiji(4, 2, 1, TEXT_RED);
    Text_FillAttributes(5, 2, 5, 2, TEXT_CYAN);
    Text_PutGaiji(78, 24, 1, TEXT_RED | TEXT_BLINK);
    CHECK(Result_Ignore(Present_Init()));
    const uint16_t tops[] = { 0, 97, 399, 400, UINT16_MAX };
    for (size_t top = 0; top < sizeof(tops) / sizeof(*tops); top++) {
        Video_ScrollUp(tops[top]);
        Text_SetVisible(top % 2 == 0);
        if (top == 2) {
            for (size_t i = 0; i < 32; i++) {
                Text_AdvanceBlink();
            }
        }
        for (uint8_t page = 0; page < 2; page++) {
            Video_ShowPage(page);
            Video_AccessPage(page ^ 1);
            const VIDEO video = *g_Video;
            const PALETTE_STATE palette = *g_Palette;
            const TEXT_DISPLAY text = *g_Text;
            for (size_t repeat = 0; repeat < 2; repeat++) {
                Gfx_BeginTick((GFX_COLOR) { 255, 0, 255, 255 });
                M_Present();
                Gfx_EndTick();
                IMAGE image;
                CHECK(Result_Ignore(Gfx_ReadScreen(&g_HeapAllocator, &image)));
                M_Check(&image);
                Image_Free(&image);
            }
            CHECK(memcmp(g_Video, &video, sizeof(video)) == 0);
            CHECK(memcmp(g_Palette, &palette, sizeof(palette)) == 0);
            CHECK(memcmp(g_Text, &text, sizeof(text)) == 0);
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
            if (g_Video->pages[page][i] != (i / 16 + i / 640 + page * 5) % 16) {
                TEST_FAIL("Presentation changed stored page %zu", page);
                break;
            }
        }
    }
    Present_Shutdown();
    Present_Shutdown();
    Text_ShutdownRam();
    Mem_Free(gaiji);
    Video_Shutdown();
}
