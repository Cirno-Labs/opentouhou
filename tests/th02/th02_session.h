#pragma once

// Sets th02/session.c's session for tests that start mid-run, through the
// PROGRAM_EVENT_START hook that replays change it through.

#include "tests/test.h"
#include "th02/session.h"

#include "core/base/hook.h"

static void TestSession_Copy(void *const arg, void *const data)
{
    const SESSION *const session = arg;
    *(SESSION *)data = *session;
}

// Replaces the whole session with session.
static inline void TestSession_Set(SESSION session)
{
    CHECK(Result_Ignore(
        Hook_Subscribe(PROGRAM_EVENT_START, TestSession_Copy, &session)));
    Session_Announce();
    Hook_Unsubscribe(PROGRAM_EVENT_START, TestSession_Copy, &session);
}
