#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/utils.h"
#include "core/gfx/draw.h"
#include "core/scene.h"

#include <string.h>

// SCENE_AGAIN asks for SCENE_PLAY as it begins; SCENE_LOOP asks for itself.
enum SCENE : int32_t {
    SCENE_MENU = 1,
    SCENE_PLAY,
    SCENE_AGAIN,
    SCENE_LOOP,
    SCENE_PAUSE,
    SCENE_OVER,
    SCENE_BROKEN,
    SCENE_COUNT,
};

enum SCENE_EVENT : int32_t {
    SCENE_EVENT_START,
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_LOSE,
    SCENE_EVENT_CLOSE,
    SCENE_EVENT_QUIT,
    SCENE_EVENT_EXIT,
    SCENE_EVENT_RESET,
    SCENE_EVENT_AGAIN,
    SCENE_EVENT_LOOP,
    SCENE_EVENT_BREAK,
    SCENE_EVENT_UNUSED,
};

// Logs "+X" for a begin and "-X" for an end, X naming the scene.
static char m_Log[64];
static SCENE m_From;
static SCENE m_Next;
static SCENE_EVENT m_Event;
static const char m_Letters[] = "?MPALUOB";

static void M_Log(const char sign, const SCENE scene)
{
    const size_t length = strlen(m_Log);
    m_Log[length] = sign;
    m_Log[length + 1] = m_Letters[scene];
    m_Log[length + 2] = '\0';
}

// Holds the copies of the payloads.
static TEST_ALLOCATOR m_Allocator;

// The payload the last begin saw, -1 when it saw none, and the copies
// alive then.
static int32_t m_Payload;
static int32_t m_LiveAtBegin;

// Mirrors the stack of the family that a game binds.
static SCENE m_Open[SCENE_STACK_DEPTH];
static int32_t m_OpenDepth;

static RESULT M_Begin(const SCENE scene, const SCENE from)
{
    M_Log('+', scene);
    m_Open[m_OpenDepth++] = scene;
    m_From = from;
    m_Event = g_SceneStack->event;
    m_Payload = -1;
    if (g_SceneStack->payload != nullptr) {
        CHECK_EQ_INT(g_SceneStack->payload_size, sizeof(m_Payload));
        memcpy(&m_Payload, g_SceneStack->payload, sizeof(m_Payload));
    }
    m_LiveAtBegin = m_Allocator.live_blocks;
    if (scene == SCENE_AGAIN) {
        Scene_Notify(SCENE_EVENT_AGAIN);
    } else if (scene == SCENE_LOOP) {
        Scene_Notify(SCENE_EVENT_LOOP);
    }
    return scene == SCENE_BROKEN ? FAIL("broken") : OK;
}

static void M_End(const SCENE next)
{
    M_Log('-', m_Open[--m_OpenDepth]);
    m_Next = next;
    m_Event = g_SceneStack->event;
}

static const SCENE_EDGE m_Menu[] = {
    { .on = SCENE_EVENT_START, .switch_to = SCENE_PLAY },
    { .on = SCENE_EVENT_EXIT, .pop = true },
    { .on = SCENE_EVENT_QUIT, .switch_to = SCENE_QUIT },
    { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET },
    { .on = SCENE_EVENT_LOOP, .switch_to = SCENE_LOOP },
    { .on = SCENE_EVENT_BREAK, .switch_to = SCENE_BROKEN },
};

static const SCENE_EDGE m_Play[] = {
    { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
    { .on = SCENE_EVENT_LOSE, .push = SCENE_OVER },
    { .on = SCENE_EVENT_QUIT, .switch_to = SCENE_MENU },
    { .on = SCENE_EVENT_AGAIN, .switch_to = SCENE_AGAIN },
};

static const SCENE_EDGE m_Again[] = {
    { .on = SCENE_EVENT_AGAIN, .switch_to = SCENE_PLAY },
};

static const SCENE_EDGE m_Loop[] = {
    { .on = SCENE_EVENT_LOOP, .switch_to = SCENE_LOOP },
};

static const SCENE_EDGE m_Pause[] = {
    { .on = SCENE_EVENT_CLOSE, .pop = true },
    { .on = SCENE_EVENT_LOSE, .push = SCENE_OVER },
};

static const SCENE_EDGE m_Over[] = {
    { .on = SCENE_EVENT_CLOSE, .pop = true },
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_MENU] = { m_Menu, ARRAY_SIZE(m_Menu) },
    [SCENE_PLAY] = { m_Play, ARRAY_SIZE(m_Play) },
    [SCENE_AGAIN] = { m_Again, ARRAY_SIZE(m_Again) },
    [SCENE_LOOP] = { m_Loop, ARRAY_SIZE(m_Loop) },
    [SCENE_PAUSE] = { m_Pause, ARRAY_SIZE(m_Pause) },
    [SCENE_OVER] = { m_Over, ARRAY_SIZE(m_Over) },
};

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_MENU,
    .begin_scene = M_Begin,
    .end_scene = M_End,
};

// Begins SCENE_MENU and clears the log.
static void M_Setup(void)
{
    m_OpenDepth = 0;
    TestAllocator_Init(&m_Allocator);
    Scene_Init(&m_Flow, &m_Allocator.allocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    m_Log[0] = '\0';
}

// Switches to SCENE_PLAY and clears the log.
static void M_Play(void)
{
    M_Setup();
    Scene_Notify(SCENE_EVENT_START);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    m_Log[0] = '\0';
}

TEST(the_first_apply_begins_the_first_scene)
{
    m_OpenDepth = 0;
    m_Log[0] = '\0';
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(g_SceneStack->depth, 0);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(m_Log, "+M");
    CHECK_EQ_INT(m_From, SCENE_NONE);
    CHECK_EQ_INT(g_SceneStack->depth, 1);
    CHECK_EQ_INT(g_SceneStack->scenes[0], SCENE_MENU);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
}

TEST(a_switch_waits_for_the_apply)
{
    M_Setup();
    CHECK(!Scene_IsSwitching());
    Scene_Notify(SCENE_EVENT_START);
    CHECK_EQ_STR(m_Log, "");
    CHECK(Scene_IsOpen(SCENE_MENU));
    CHECK(Scene_IsSwitching());
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!Scene_IsSwitching());
    CHECK_EQ_STR(m_Log, "-M+P");
    CHECK_EQ_INT(m_Next, SCENE_PLAY);
    CHECK_EQ_INT(m_From, SCENE_MENU);
    CHECK_EQ_INT(m_Event, SCENE_EVENT_START);
    CHECK(!Scene_IsOpen(SCENE_MENU));
    CHECK(Scene_IsOpen(SCENE_PLAY));
}

TEST(an_event_with_no_edge_is_ignored)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_UNUSED);
    Scene_Notify(SCENE_EVENT_START);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
    CHECK_EQ_STR(m_Log, "");
    CHECK_EQ_INT(g_SceneStack->scenes[0], SCENE_PLAY);
}

TEST(the_last_switch_wins)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_QUIT);
    Scene_Notify(SCENE_EVENT_AGAIN);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(m_Log, "-P+A-A+P");
}

TEST(a_switch_asked_for_as_a_scene_begins_applies_at_once)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_AGAIN);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(m_Log, "-P+A-A+P");
    CHECK_EQ_INT(m_From, SCENE_AGAIN);
    CHECK_EQ_INT(g_SceneStack->depth, 1);
    CHECK_EQ_INT(g_SceneStack->scenes[0], SCENE_PLAY);
}

TEST(an_apply_switches_three_times_at_most)
{
    M_Setup();
    Scene_Notify(SCENE_EVENT_LOOP);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(m_Log, "-M+L-L+L-L+L");
    m_Log[0] = '\0';
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(m_Log, "-L+L-L+L-L+L");
}

TEST(a_push_begins_at_once_over_the_top)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_PAUSE);
    CHECK_EQ_STR(m_Log, "+U");
    CHECK_EQ_INT(m_From, SCENE_PLAY);
    CHECK_EQ_INT(m_Event, SCENE_EVENT_PAUSE);
    CHECK_EQ_INT(g_SceneStack->depth, 2);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
}

TEST(a_push_and_a_pop_are_looked_up_in_the_top_scene)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_PAUSE);
    Scene_Notify(SCENE_EVENT_PAUSE);
    CHECK_EQ_STR(m_Log, "+U");
    Scene_Notify(SCENE_EVENT_LOSE);
    CHECK_EQ_STR(m_Log, "+U+O");
    CHECK_EQ_INT(m_From, SCENE_PAUSE);
    Scene_Notify(SCENE_EVENT_CLOSE);
    CHECK_EQ_STR(m_Log, "+U+O-O");
    CHECK_EQ_INT(m_Next, SCENE_NONE);
    Scene_Notify(SCENE_EVENT_CLOSE);
    CHECK_EQ_STR(m_Log, "+U+O-O-U");
    CHECK_EQ_INT(g_SceneStack->depth, 1);
    Scene_Notify(SCENE_EVENT_CLOSE);
    CHECK_EQ_INT(g_SceneStack->depth, 1);
}

TEST(a_switch_is_looked_up_in_the_bottom_scene)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_PAUSE);
    Scene_Notify(SCENE_EVENT_QUIT);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(m_Log, "+U-U-P+M");
    CHECK_EQ_INT(m_Next, SCENE_MENU);
    CHECK_EQ_INT(m_From, SCENE_PLAY);
}

TEST(a_full_stack_takes_no_push)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_PAUSE);
    Scene_Notify(SCENE_EVENT_LOSE);
    CHECK_EQ_INT(g_SceneStack->depth, SCENE_STACK_DEPTH);
    m_Log[0] = '\0';
    Scene_Notify(SCENE_EVENT_LOSE);
    CHECK_EQ_STR(m_Log, "");
}

TEST(popping_the_last_scene_quits)
{
    M_Setup();
    Scene_Notify(SCENE_EVENT_EXIT);
    CHECK_EQ_STR(m_Log, "-M");
    CHECK_EQ_INT(m_Next, SCENE_NONE);
    CHECK_EQ_INT(m_Event, SCENE_EVENT_EXIT);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_QUIT);
    Scene_Notify(SCENE_EVENT_START);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_QUIT);
}

TEST(a_switch_to_quit_quits_and_ends_no_scene)
{
    M_Setup();
    Scene_Notify(SCENE_EVENT_QUIT);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_QUIT);
    CHECK_EQ_STR(m_Log, "");
}

TEST(a_switch_to_reset_resets_and_ends_no_scene)
{
    M_Setup();
    Scene_Notify(SCENE_EVENT_RESET);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_RESET);
    CHECK_EQ_STR(m_Log, "");
}

TEST(a_scene_that_fails_to_begin_quits)
{
    M_Setup();
    Scene_Notify(SCENE_EVENT_BREAK);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_QUIT);
    CHECK_EQ_STR(m_Log, "-M+B");
}

TEST(a_switch_shows_a_copy_of_the_payload_to_the_begin)
{
    M_Setup();
    int32_t payload = 7;
    Scene_NotifyWith(SCENE_EVENT_START, &payload, sizeof(payload));
    payload = 8;
    CHECK_EQ_INT(m_Allocator.live_blocks, 1);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_INT(m_Payload, 7);
    CHECK_EQ_INT(m_LiveAtBegin, 1);
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
    CHECK_EQ_INT(m_Allocator.size_errors, 0);
    CHECK(g_SceneStack->payload == nullptr);
}

TEST(a_push_shows_the_payload_to_the_begin)
{
    M_Play();
    const int32_t payload = 5;
    Scene_NotifyWith(SCENE_EVENT_PAUSE, &payload, sizeof(payload));
    CHECK_EQ_INT(m_Payload, 5);
    CHECK_EQ_INT(m_LiveAtBegin, 1);
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
    CHECK(g_SceneStack->payload == nullptr);
}

TEST(an_event_with_no_payload_shows_none)
{
    M_Play();
    Scene_Notify(SCENE_EVENT_PAUSE);
    CHECK_EQ_INT(m_Payload, -1);
    CHECK_EQ_INT(m_LiveAtBegin, 0);
}

TEST(an_ignored_event_keeps_no_payload)
{
    M_Play();
    const int32_t payload = 5;
    Scene_NotifyWith(SCENE_EVENT_UNUSED, &payload, sizeof(payload));
    Scene_NotifyWith(SCENE_EVENT_CLOSE, &payload, sizeof(payload));
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
}

TEST(a_pop_quit_or_reset_keeps_no_payload)
{
    M_Play();
    const int32_t payload = 5;
    Scene_Notify(SCENE_EVENT_PAUSE);
    Scene_NotifyWith(SCENE_EVENT_CLOSE, &payload, sizeof(payload));
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
    M_Setup();
    Scene_NotifyWith(SCENE_EVENT_QUIT, &payload, sizeof(payload));
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
    Scene_NotifyWith(SCENE_EVENT_RESET, &payload, sizeof(payload));
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_RESET);
}

TEST(the_last_switch_frees_the_payload_it_replaces)
{
    M_Setup();
    const int32_t first = 1;
    const int32_t second = 2;
    Scene_NotifyWith(SCENE_EVENT_START, &first, sizeof(first));
    Scene_NotifyWith(SCENE_EVENT_LOOP, &second, sizeof(second));
    CHECK_EQ_INT(m_Allocator.live_blocks, 1);
    Scene_NotifyWith(SCENE_EVENT_QUIT, &first, sizeof(first));
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
}

TEST(init_frees_the_payload_of_a_switch_that_waits)
{
    M_Setup();
    const int32_t payload = 1;
    Scene_NotifyWith(SCENE_EVENT_START, &payload, sizeof(payload));
    Scene_Init(&m_Flow, &m_Allocator.allocator);
    CHECK_EQ_INT(m_Allocator.live_blocks, 0);
}

// Draws, in a tick of its own, quad 1 through view 1 with its camera at x.
static void M_DrawTick(const float x, const SCENE_EVENT event)
{
    Gfx_BeginTick((GFX_COLOR) {});
    if (event != SCENE_EVENT_UNUSED) {
        Scene_Notify(event);
        Scene_Apply();
    }
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 1;
    view.view.m[3][0] = x;
    Gfx_SetView(&view);
    const GFX_STATE state = {};
    const GFX_VERTEX vertices[4] = {
        { .position = { x, 0.0f, 0.0f } },
        { .position = { x + 1.0f, 0.0f, 0.0f } },
        { .position = { x + 1.0f, 1.0f, 0.0f } },
        { .position = { x, 1.0f, 0.0f } },
    };
    Gfx_DrawQuad(&state, nullptr, vertices, 1);
    Gfx_EndTick();
}

// Checks that the tick in which event begins a scene blends its quad but
// not its view, and that the tick after it blends both.
static void M_CheckCut(const SCENE_EVENT event)
{
    M_Play();
    GfxRecorder_Start();
    M_DrawTick(0.0f, SCENE_EVENT_UNUSED);
    M_DrawTick(4.0f, event);
    CHECK(GfxRecorder_BlendView(0.5f, 0)->view.m[3][0] == 4.0f);
    CHECK(GfxRecorder_Blend(0.5f, 0)[0].position.x == 2.0f);
    M_DrawTick(8.0f, SCENE_EVENT_UNUSED);
    CHECK(GfxRecorder_BlendView(0.5f, 0)->view.m[3][0] == 6.0f);
    GfxRecorder_Stop();
}

TEST(a_push_keeps_the_views_from_blending_for_a_tick)
{
    M_CheckCut(SCENE_EVENT_PAUSE);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
}

TEST(a_switch_keeps_the_views_from_blending_for_a_tick)
{
    M_CheckCut(SCENE_EVENT_QUIT);
    CHECK(Scene_IsOpen(SCENE_MENU));
}
