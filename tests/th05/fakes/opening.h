#pragma once

// A fake OP for the program tests: OpeningAssets_Load and
// SelectAssets_Load leave the assets empty, and g_SceneOpening holds the
// program open until the host quits.

#include "th05/assets/loaders/opening.h"
#include "th05/assets/loaders/select.h"
