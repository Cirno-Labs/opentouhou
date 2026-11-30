#include "th03/scheduler.h"

#include <string.h>

static void M_Advance(
    SCHEDULER *const scheduler, const SCHEDULER_SERVICES *const services)
{
    scheduler->frame++;
    scheduler->result_frame = (uint16_t)(scheduler->result_frame + 1u);
    services->advance(services->context);
    scheduler->step = SCHEDULER_UPDATE;
}

static void M_Present(
    SCHEDULER *const scheduler, WAIT_CLOCK *const clock,
    const SCHEDULER_SERVICES *const services)
{
    const uint16_t needed =
        scheduler->render_timing ? 0 : scheduler->reset_frames;
    if (clock->count1 < needed) {
        scheduler->step = SCHEDULER_PRESENT;
        return;
    }
    if (!scheduler->render_timing) {
        Wait_ResetFrame(clock);
        scheduler->reset_frames = 1;
    }
    services->present(services->context, scheduler->page_back ? 1 : 0);
    scheduler->page_back = !scheduler->page_back;
    scheduler->draws++;
    M_Advance(scheduler, services);
}

void Scheduler_Init(SCHEDULER *const scheduler)
{
    memset(scheduler, 0, sizeof(*scheduler));
    scheduler->reset_frames = 1;
}

SCHEDULER_RESULT Scheduler_Refresh(
    SCHEDULER *const scheduler, WAIT_CLOCK *const clock,
    const SCHEDULER_SERVICES *const services, bool cancel)
{
    void *const context = services->context;
    if (scheduler->result != SCHEDULER_RUNNING) {
        return scheduler->result;
    }
    scheduler->refreshes++;
    if (scheduler->step == SCHEDULER_PRESENT) {
        M_Present(scheduler, clock, services);
        return scheduler->result;
    }
    if (scheduler->paused) {
        scheduler->paused = services->pause_refresh(context);
        if (scheduler->paused) {
            return scheduler->result;
        }
        cancel = false;
    }
    if (scheduler->step == SCHEDULER_UPDATE) {
        if (scheduler->quit_requested) {
            scheduler->result = SCHEDULER_QUIT;
            return scheduler->result;
        }
        services->update(context);
        scheduler->step = SCHEDULER_AFTER_PAUSE;
        if (cancel) {
            services->begin_pause(context);
            scheduler->paused = true;
            return scheduler->result;
        }
    }
    if (scheduler->step == SCHEDULER_AFTER_PAUSE) {
        if (services->begin_warning(context)) {
            scheduler->step = SCHEDULER_FLASH;
            return scheduler->result;
        }
    } else if (scheduler->step == SCHEDULER_FLASH) {
        if (cancel) {
            services->begin_pause(context);
            scheduler->paused = true;
            return scheduler->result;
        }
        if (services->warning_refresh(context)) {
            return scheduler->result;
        }
    }
    services->warnings(context);
    services->background(context);
    if (!scheduler->render_timing || (scheduler->result_frame & 1) != 0) {
        scheduler->result = services->draw(context);
        if (scheduler->result == SCHEDULER_RUNNING) {
            M_Present(scheduler, clock, services);
        }
    } else {
        M_Advance(scheduler, services);
    }
    return scheduler->result;
}
