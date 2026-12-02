#include "tests/test.h"
#include "th04/display/text.h"
#include "th04/transition.h"

static void M_Enter(void)
{
    Text_InitRam();
    Transition_Begin();
    for (size_t frame = 0; frame < 72; frame++) {
        CHECK_EQ_INT(Transition_UpdateOverlay(false), OVERLAY_NO_EVENT);
    }
    CHECK_EQ_INT(Transition_UpdateOverlay(false), OVERLAY_START_TITLES);
}

static void M_End(void)
{
    Transition_End();
    Text_ShutdownRam();
}

TEST(entry_and_leave_share_the_clock_and_keep_zero_boundary)
{
    Text_InitRam();
    Transition_Begin();
    for (size_t frame = 0; frame < 72; frame++) {
        const OVERLAY_EVENT event = Transition_UpdateOverlay(false);
        CHECK_EQ_INT(event, OVERLAY_NO_EVENT);
        if (frame == 8) {
            CHECK_EQ_INT(g_Text->codes[1][4], 0x3f56);
            CHECK_EQ_INT(g_Text->codes[1][5], 0xbf56);
            CHECK_EQ_INT(g_Text->attributes[1][4], TEXT_BLACK);
        }
    }
    CHECK_EQ_INT(g_Transition->overlay_time, 72);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_ENTER);
    CHECK_EQ_INT(Transition_UpdateOverlay(false), OVERLAY_START_TITLES);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_TITLES);
    CHECK_EQ_INT(g_Text->codes[23][51], ' ');
    CHECK_EQ_INT(g_Text->attributes[23][51], TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[24][51], 0);
    Transition_StartLeave();
    CHECK_EQ_INT(g_Transition->overlay_time, 72);
    for (size_t frame = 0; frame < 72; frame++) {
        Transition_UpdateOverlay(false);
    }
    CHECK_EQ_INT(g_Transition->overlay_time, 0);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_LEAVE);
    CHECK_EQ_INT(g_Text->codes[1][4], 0x3f56);
    Transition_UpdateOverlay(false);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    CHECK_EQ_INT(g_Text->codes[1][4], ' ');
    CHECK_EQ_INT(g_Text->attributes[1][4], TEXT_BLACK | TEXT_REVERSE);
    M_End();
}

TEST(demo_completion_writes_the_compiled_nine_glyph_marker)
{
    Text_InitRam();
    Transition_Begin();
    for (size_t frame = 0; frame < 72; frame++) {
        Transition_UpdateOverlay(true);
    }
    CHECK_EQ_INT(Transition_UpdateOverlay(true), OVERLAY_START_DEMO);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    CHECK_EQ_INT(g_Text->codes[12][18], 0x2d57);
    CHECK_EQ_INT(g_Text->codes[12][19], 0xad57);
    CHECK_EQ_INT(g_Text->codes[12][34], 0x4257);
    CHECK_EQ_INT(g_Text->codes[12][35], 0xc257);
    CHECK_EQ_INT(g_Text->codes[12][36], ' ');
    CHECK_EQ_INT(g_Text->attributes[12][18], TEXT_YELLOW | TEXT_BLINK);
    CHECK_EQ_INT(g_Text->attributes[12][35], TEXT_YELLOW | TEXT_BLINK);
    CHECK_EQ_INT(g_Text->attributes[12][36], TEXT_WHITE);
    M_End();
}

TEST(ordinary_dialogue_resumes_without_repeating_prefix)
{
    M_Enter();
    Transition_BeginDeparture(DEPARTURE_ORDINARY);
    TRANSITION_STEP step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_DIALOGUE);
    CHECK(step.set_tone);
    CHECK_EQ_INT(step.tone, 60);
    CHECK(step.add_graze);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 0);
    for (size_t frame = 0; frame < 20; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
        CHECK(!step.set_tone);
        CHECK(!step.add_graze);
        CHECK(!step.reset_homing);
    }
    Transition_ResumeDeparture();
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_BONUS);
    CHECK(!step.set_tone);
    CHECK(!step.add_graze);
    CHECK(step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 1);
    for (size_t frame = 1; frame < 416; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_FADE);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_LEAVE);
    CHECK_EQ_INT(g_Transition->overlay_time, 72);
    CHECK_EQ_INT(g_Transition->departure_frame, 417);
    CHECK(step.reset_homing);
    for (size_t frame = 417; frame < 488; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_NEXT_STAGE);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 488);
    CHECK_EQ_INT(g_Transition->departure, DEPARTURE_DELAY);
    for (size_t frame = 0; frame < 20; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
        CHECK(!step.set_tone);
        CHECK(!step.reset_homing);
        CHECK_EQ_INT(g_Transition->departure_frame, 488);
    }
    Transition_ResumeDeparture();
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
    CHECK(!step.set_tone);
    CHECK(step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 489);
    M_End();
}

TEST(final_and_extra_end_before_the_actor_suffix)
{
    M_Enter();
    Transition_BeginDeparture(DEPARTURE_FINAL);
    TRANSITION_STEP step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_ALL_CLEAR);
    CHECK(step.add_graze);
    CHECK(step.reset_homing);
    for (size_t frame = 1; frame < 416; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_END_GAME);
    CHECK(step.set_tone);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 416);
    CHECK_EQ_INT(g_Transition->departure, DEPARTURE_ENDED);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_TITLES);
    step = Transition_UpdateDeparture();
    CHECK(!step.set_tone);
    Transition_BeginDeparture(DEPARTURE_EXTRA_FINAL);
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_DIALOGUE);
    CHECK(step.add_graze);
    Transition_ResumeDeparture();
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_ALL_CLEAR);
    CHECK(!step.reset_homing);
    CHECK(!step.set_tone);
    CHECK_EQ_INT(g_Transition->departure_frame, 1);
    step = Transition_UpdateDeparture();
    CHECK(step.reset_homing);
    for (size_t frame = 2; frame < 416; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_END_EXTRA);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 416);
    M_End();
}
