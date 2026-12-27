#pragma once

#include "th095/scene.h"

// Runs the help, pushed over the title: a list of topics, and a page of
// each that takes the whole screen.

#define HELP_PAGE_COUNT 9

// Names the ANM file of a page, from 0 below HELP_PAGE_COUNT, whose image
// shows it.
#define HELP_PAGE_PATH "help_%.2d.anm"

// Runs the help at calc priority 4. Left and right turn the pages; confirm
// or cancel goes back to the list, and cancel there to the title.
extern const SCENE_STRATEGY g_SceneHelp;
