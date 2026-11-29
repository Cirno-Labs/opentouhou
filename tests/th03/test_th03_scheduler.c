#include "tests/test.h"
#include "th03/scheduler.h"

typedef struct {
    WAIT_CLOCK clock;
    WAIT wait;
    bool reset_warning_wait;
    char events[256];
    size_t count;
    uint8_t page;
    bool flash;
    uint8_t flash_left;
    bool keep_paused;
    SCHEDULER_RESULT draw_result;
} FIXTURE;

static void M_Event(FIXTURE *const fixture, const char event)
{
    CHECK(fixture->count + 1 < sizeof(fixture->events));
    fixture->events[fixture->count++] = event;
    fixture->events[fixture->count] = 0;
}

static void M_Update(void *const context)
{
    M_Event(context, 'U');
}

static void M_BeginPause(void *const context)
{
    M_Event(context, 'P');
}

static bool M_Pause(void *const context)
{
    FIXTURE *const fixture = context;
    M_Event(fixture, 'p');
    return fixture->keep_paused;
}

static bool M_BeginWarning(void *const context)
{
    FIXTURE *const fixture = context;
    M_Event(fixture, 'W');
    const bool flash = fixture->flash;
    fixture->flash = false;
    return flash;
}

static bool M_Warning(void *const context)
{
    FIXTURE *const fixture = context;
    M_Event(fixture, 'F');
    fixture->flash_left--;
    if (fixture->flash_left == 0 && fixture->reset_warning_wait) {
        Wait_Delay(&fixture->wait, &fixture->clock, 0);
    }
    return fixture->flash_left != 0;
}

static void M_Warnings(void *const context)
{
    M_Event(context, 'w');
}

static void M_Background(void *const context)
{
    M_Event(context, 'B');
}

static SCHEDULER_RESULT M_Draw(void *const context)
{
    FIXTURE *const fixture = context;
    M_Event(fixture, 'D');
    return fixture->draw_result;
}

static void M_Present(void *const context, const uint8_t page)
{
    FIXTURE *const fixture = context;
    M_Event(fixture, 'V');
    fixture->page = page;
}

static void M_Advance(void *const context)
{
    M_Event(context, 'A');
}

static SCHEDULER_SERVICES M_Services(FIXTURE *const fixture)
{
    return (SCHEDULER_SERVICES) {
        .update = M_Update,
        .begin_pause = M_BeginPause,
        .pause_refresh = M_Pause,
        .begin_warning = M_BeginWarning,
        .warning_refresh = M_Warning,
        .warnings = M_Warnings,
        .background = M_Background,
        .draw = M_Draw,
        .present = M_Present,
        .advance = M_Advance,
        .context = fixture,
    };
}

static SCHEDULER_RESULT M_Refresh(
    SCHEDULER *const scheduler, const SCHEDULER_SERVICES *const services,
    const bool cancel)
{
    FIXTURE *const fixture = services->context;
    Wait_VSync(&fixture->clock);
    return Scheduler_Refresh(scheduler, &fixture->clock, services, cancel);
}

TEST(double_refresh_wait_presents_without_repeating_update_or_draw)
{
    FIXTURE fixture = {};
    const SCHEDULER_SERVICES services = M_Services(&fixture);
    SCHEDULER scheduler;
    Scheduler_Init(&scheduler);
    scheduler.reset_frames = 2;
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWwBD");
    CHECK_EQ_INT(scheduler.frame, 0);
    CHECK_EQ_INT(scheduler.step, SCHEDULER_PRESENT);
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, true), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWwBDVA");
    CHECK_EQ_INT(scheduler.frame, 1);
    CHECK_EQ_INT(scheduler.draws, 1);
    CHECK_EQ_INT(scheduler.reset_frames, 1);
    CHECK_EQ_INT(fixture.page, 0);
}

TEST(pause_quit_finishes_the_interrupted_iteration_once)
{
    FIXTURE fixture = { .keep_paused = true };
    const SCHEDULER_SERVICES services = M_Services(&fixture);
    SCHEDULER scheduler;
    Scheduler_Init(&scheduler);
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, true), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UP");
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UPp");
    fixture.keep_paused = false;
    scheduler.quit_requested = true;
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UPppWwBDVA");
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_QUIT);
    CHECK_EQ_STR(fixture.events, "UPppWwBDVA");
}

TEST(warning_freezes_updates_for_all_27_physical_refreshes)
{
    FIXTURE fixture = { .flash = true, .flash_left = 27 };
    const SCHEDULER_SERVICES services = M_Services(&fixture);
    SCHEDULER scheduler;
    Scheduler_Init(&scheduler);
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    for (size_t refresh = 0; refresh < 26; refresh++) {
        CHECK_EQ_INT(
            M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
        CHECK_EQ_INT(scheduler.frame, 0);
    }
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_INT(scheduler.frame, 1);
    CHECK_EQ_INT(scheduler.refreshes, 28);
    CHECK_EQ_INT(scheduler.draws, 1);
    CHECK_EQ_INT(fixture.events[0], 'U');
    CHECK_EQ_STR(fixture.events + 29, "wBDVA");
}

TEST(skips_keep_background_work_and_wrap_original_frame_widths)
{
    FIXTURE fixture = {};
    const SCHEDULER_SERVICES services = M_Services(&fixture);
    SCHEDULER scheduler;
    Scheduler_Init(&scheduler);
    scheduler.render_timing = true;
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWwBA");
    CHECK_EQ_INT(scheduler.draws, 0);
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWwBAUWwBDVA");
    scheduler.frame = UINT32_MAX;
    scheduler.result_frame = UINT16_MAX;
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_INT(scheduler.frame, 0);
    CHECK_EQ_INT(scheduler.result_frame, 0);
    fixture.draw_result = SCHEDULER_NEXT_ROUND;
    scheduler.render_timing = false;
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_NEXT_ROUND);
    CHECK_EQ_INT(scheduler.frame, 0);
}

TEST(warning_wait_restarts_the_shared_presentation_counter)
{
    FIXTURE fixture = { .flash = true,
                        .flash_left = 1,
                        .reset_warning_wait = true };
    const SCHEDULER_SERVICES services = M_Services(&fixture);
    SCHEDULER scheduler;
    Scheduler_Init(&scheduler);
    scheduler.reset_frames = 2;
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWFwBD");
    CHECK_EQ_INT(fixture.clock.count1, 0);
    CHECK_EQ_INT(scheduler.frame, 0);
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWFwBD");
    CHECK_EQ_INT(M_Refresh(&scheduler, &services, false), SCHEDULER_RUNNING);
    CHECK_EQ_STR(fixture.events, "UWFwBDVA");
    CHECK_EQ_INT(fixture.clock.count1, 0);
    CHECK_EQ_INT(fixture.clock.count2, 4);
    CHECK_EQ_INT(scheduler.frame, 1);
}
