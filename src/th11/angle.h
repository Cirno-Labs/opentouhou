#pragma once

// Normalizes the angles of the script, stage and player modules.

// Returns value turned into the range from -pi to pi, giving up after 34
// turns as Angle_AddNormalizeWide does. A zero, of either sign, returns
// unchanged.
float Angle_Normalize(float value);
