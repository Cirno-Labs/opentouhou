#pragma once

// g_Tram is read-only outside th02/display/text.c; this fixture pulls in
// the module's private storage so tests can poke it directly for setup
// and assertions.
#include "th02/display/text.c"
