#pragma once

// Reaches th04/session.c's session for tests that start mid-run, through
// the PROGRAM_EVENT_START hook that may change it.

#include "tests/test.h"
#include "th04/session.h"

#include "core/base/hook.h"

static void TestSession_Take(void *const arg, void *const data)
{
    *(SESSION **)arg = data;
}

// Returns the live session, which the test may change between verbs.
static inline SESSION *TestSession_Edit(void)
{
    SESSION *session = nullptr;
    CHECK(Result_Ignore(
        Hook_Subscribe(PROGRAM_EVENT_START, TestSession_Take, &session)));
    Session_Announce();
    Hook_Unsubscribe(PROGRAM_EVENT_START, TestSession_Take, &session);
    return session;
}
