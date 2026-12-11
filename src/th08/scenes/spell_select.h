#pragma once

#include "th08/scene.h"

// Runs the spell card practice pushed over the title: the stage lists with
// the shot to play, the cards of a list with their records, and the start.

// Runs the spell card practice at calc priority 2 and draw priority 0. It
// opens on the stage lists, and after a practice walks back to the card
// list of the card practised. A card starts once any shot attempted it, a
// Last Word also once open; the start keeps the card in the session, and
// a Last Word plays on its stage on Normal.
extern const SCENE_STRATEGY g_SceneSpellSelect;
