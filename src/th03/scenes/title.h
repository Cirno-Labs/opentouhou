#pragma once

// The title reveal and the menu boxes with OP's input and seed call order.

#include "th03/scene.h"

#include "pc98/zun/menu.h"

// Reveals the title once per opening process; a return from a menu screen
// fades back in and resumes the blocked menu iteration.
extern const SCENE_STRATEGY g_SceneTitle;

// Starts OP.EXE again: resets the character select, the Music Room and the
// title's started flag, then begins the title, or the versus character select a
// finished match returns to.
extern const SCENE_STRATEGY g_SceneOpening;

// The keys and rules of the title's menus, which the scene sets up.
extern const MENU_STRATEGY g_TitleMenu;
