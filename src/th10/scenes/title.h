#pragma once

// Runs the title screen: so far its entry, which clears the loading
// screen's sprites and starts the title's music and sprites. The menus
// come with the front-end.

#include "core/base/result.h"

// Raised at the start of the calc in which the title first runs, before
// the calc chain; data is nullptr.
#define TITLE_EVENT_START "title/start"

// Loads title.anm and title_v.anm and adds the calc element (priority 6),
// which waits for Title_Poll.
RESULT Title_Create(void);

// Starts the title, at the start of a calc, once the loading screen has
// drawn its 300 frames: removes sig.anm's sprite, frees the file and lets the
// calc element run. Does nothing before Title_Create or after the start.
void Title_Poll(void);
