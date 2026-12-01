#pragma once

// The options menu entered from the main menu: difficulty, music, lives,
// bombs and the effects toggle.

#include "th02/assets/fonts.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/screens/menu.h"
#include "th02/screens/title.h"
#include "th02/session.h"
#include "th02/settings.h"

typedef FONTS_TEXT OPTIONS_TEXT;

typedef struct {
    bool ready;
    bool input;
} OPTIONS_SAMPLE;

typedef struct {
    bool wait_frame;
    bool return_main;
    // The menu's ready and input gates after the update.
    OPTIONS_SAMPLE sample;
} OPTIONS_EVENTS;

// What the main menu hands the options menu: the shared state the main
// menu owns, and the nav and idle counter the two menus share.
typedef struct {
    SESSION *session;
    SETTINGS *settings;
    const TITLE_ASSETS *assets;
    const OPTIONS_TEXT *text;
    TRAM_CONSOLE *console;
    uint8_t clear_attribute;
    MENU_NAV *nav;
    uint16_t *idle_frame;
} OPTIONS_CONTEXT;

// Loads the three reduce-effects labels.
RESULT Options_Load(
    const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    OPTIONS_TEXT out[3]);

void Options_Init(void);
void Options_Begin(const OPTIONS_CONTEXT *context);
OPTIONS_EVENTS Options_Update(uint16_t keys);
