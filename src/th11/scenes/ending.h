#pragma once

#include "th11/scene_strategy.h"

// Runs the ending of the e*.msg scripts and, after a good one, the staff
// roll of staff.msg: pictures, text lines, music and fades.

// Runs the ending of g_Session's run at calc priority 28 and marks it
// seen with Progress_MarkEnding. Reports failure when the script or text
// animations cannot load. Owns the script, line trees and four ANM slots.
extern const SCENE_STRATEGY g_SceneEnding;
