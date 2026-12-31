// Keeps the call log that the fakes write.
#include "tests/th11/fakes/fake.h"

#include "core/base/assert.h"

#include <string.h>

FAKE_LOG g_FakeLog;

void Fake_Clear(void)
{
    memset(&g_FakeLog, 0, sizeof(g_FakeLog));
}

void Fake_Log(const char *const name)
{
    const size_t length = strlen(name);
    const size_t room = sizeof(g_FakeLog.text) - (size_t)g_FakeLog.length;
    // The name, its space and the nul must fit.
    ASSERT(length + 2 <= room);
    memcpy(&g_FakeLog.text[g_FakeLog.length], name, length);
    g_FakeLog.length += (int32_t)length;
    g_FakeLog.text[g_FakeLog.length++] = ' ';
    g_FakeLog.text[g_FakeLog.length] = '\0';
}
