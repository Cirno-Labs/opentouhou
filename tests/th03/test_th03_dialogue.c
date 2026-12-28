#include "tests/test.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/video.h"
#include "th03/scenes/bonus_story.h"
#include "th03/scenes/dialogue.h"

#include "core/base/arena.h"

#include <string.h>

static ARENA m_Arena;

static void M_Init(const uint8_t stage)
{
    Fake_Reset();
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    memset(&fake_Kept, 0, sizeof(fake_Kept));
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    Arena_Create(&m_Arena, "TH03 dialogue test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&m_Arena));
    for (int32_t character = 0; character < 9; character++) {
        fake_Assets.cutscenes.dialogue[character][0].count =
            100 + character * 2;
        fake_Assets.cutscenes.dialogue[character][1].count =
            101 + character * 2;
    }
    fake_Assets.cutscenes.bonus.count = 40;
    Session_SelectCharacter(0, 5);
    for (uint8_t i = 0; i < stage; i++) {
        Session_AdvanceStage();
    }
}

TEST(final_dialogue_plays_the_second_part_and_keeps_its_first_read)
{
    M_Init(STAGE_9);
    fake_Input = (INPUT_FRAME) { .single = GAME_KEY_OK };
    fake_Screens.cutscene =
        (CUTSCENE_EVENTS) { .sensed = true, .complete = true };
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_WINNER)));
    CHECK_EQ_INT(fake_Screens.script, 101 + Session_GetCharacter(5) * 2);
    CHECK_EQ_INT(Fake_CallCount("Input_Keep"), 1);
    CHECK(fake_Kept.interface_input);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_NEXT_STAGE);
    Arena_Free(&m_Arena);
}

TEST(dialogue_drops_the_read_that_ends_it)
{
    M_Init(STAGE_8);
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_WINNER)));
    CHECK_EQ_INT(fake_Screens.script, 100 + Session_GetCharacter(5) * 2);
    CHECK_EQ_INT(fake_Scene.event, FAKE_SCENE_NO_EVENT);
    fake_Screens.cutscene = (CUTSCENE_EVENTS) { .sensed = true };
    g_SceneDialogue.update();
    CHECK_EQ_INT(Fake_CallCount("Input_Keep"), 1);
    fake_Screens.cutscene.complete = true;
    g_SceneDialogue.update();
    CHECK_EQ_INT(Fake_CallCount("Input_Keep"), 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_NEXT_STAGE);
    Arena_Free(&m_Arena);
}

TEST(bonus_returns_to_the_opening)
{
    M_Init(STAGE_CLEAR);
    CHECK(Result_Ignore(g_SceneBonusStory.begin(SCENE_HIGH_SCORES)));
    CHECK_EQ_INT(fake_Screens.script, 40);
    fake_Screens.cutscene = (CUTSCENE_EVENTS) { .complete = true };
    g_SceneBonusStory.update();
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    Arena_Free(&m_Arena);
}
