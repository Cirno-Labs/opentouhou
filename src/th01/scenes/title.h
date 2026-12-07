#pragma once

// OP: the title sequence and its main menu.

#include "th01/scene.h"

#include "pc98/zun/menu.h"

// Runs OP from its fade-in to the main menu, which starts a run, pushes the
// options or quits.
extern const SCENE_STRATEGY g_SceneTitle;

// The keys and rules of the title's and the options' menus.
extern const MENU_STRATEGY g_TitleMenu;
