#pragma once

// Changes th01/session.c's session for tests that start mid-run, through
// the PROGRAM_EVENT_START hook that replays change it through.

#include "tests/test.h"
#include "th01/session.h"

#include "core/base/hook.h"

static void TestSession_Capture(void *const arg, void *const data)
{
    *(SESSION **)arg = data;
}

// Returns the session that Session_Announce raises, for a test to change.
static inline SESSION *TestSession_Edit(void)
{
    SESSION *session = nullptr;
    CHECK(Result_Ignore(
        Hook_Subscribe(PROGRAM_EVENT_START, TestSession_Capture, &session)));
    Session_Announce();
    Hook_Unsubscribe(PROGRAM_EVENT_START, TestSession_Capture, &session);
    return session;
}
