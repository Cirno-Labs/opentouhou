#include "tests/th02/fakes/opening.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

FAKE_OPENING fake_Opening;

OPENING_SAMPLE Opening_Sample(void)
{
    Fake_Called("Opening_Sample");
    return (OPENING_SAMPLE) {};
}

void Opening_Begin(
    const OPENING_ASSETS *assets, TH02_SESSION *session,
    TH02_SETTINGS *settings, const HIGH_SCORES *scores,
    OPTIONS_MENU_SOUND *sound, TRAM_CONSOLE *console,
    const OPENING_AUDIO *audio, uint8_t next_demo)
{
    Fake_Called("Opening_Begin");
}

void Opening_BeginProgram(void)
{
    Fake_Called("Opening_BeginProgram");
}

void Opening_BeginDemoReturn(uint16_t keys)
{
    Fake_Called("Opening_BeginDemoReturn");
}

void Opening_DemoStarted(uint8_t demo)
{
    Fake_Called("Opening_DemoStarted");
}

OPENING_EVENTS Opening_Update(
    bool reference_edge, uint16_t keys, bool skip_logo)
{
    Fake_Called("Opening_Update");
    return fake_Opening.events;
}

MAIN_MENU_EVENTS Opening_Resume(uint16_t keys)
{
    Fake_Called("Opening_Resume");
    return (MAIN_MENU_EVENTS) {};
}

void Opening_Shutdown(void)
{
    Fake_Called("Opening_Shutdown");
}

RESULT Opening_Load(
    VFS *files, TEXT_FONT *font, const ALLOCATOR *allocator,
    OPENING_ASSETS *assets)
{
    Fake_Called("Opening_Load");
    return Fake_GetReturn("Opening_Load", 0) != 0
        ? FAIL("Opening_Load fake failure")
        : OK;
}
