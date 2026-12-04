#pragma once

// A fake th02/scenes/title.c: the strategy logs Title_Begin and
// Title_Update, and each update acts on the menu event in fake_Title as
// the real scene does.

#include "th02/scenes/title.h"

typedef struct {
    TITLE_MENU_ACTION action;
    bool quit;
} FAKE_TITLE;

extern FAKE_TITLE fake_Title;
