#pragma once

// Text RAM: the PC-98's 80x25 text layer over the graphics, with the writes
// that fill it, its blinking display, the DOS console, the scanout and the
// CP932 text fields of the game's files.

#include "th02/assets/fields.h"
#include "th02/tram/cells.h"
#include "th02/tram/console.h"
#include "th02/tram/display.h"
#include "th02/tram/scanout.h"
