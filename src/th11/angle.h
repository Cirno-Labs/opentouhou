#pragma once

// Normalizes and compares angles for the th11 modules.

// Returns value turned into the range from -pi to pi, giving up after 34
// turns as Angle_AddNormalizeWide does. A zero, of either sign, returns
// unchanged.
float Angle_Normalize(float value);

// Returns target minus current, wrapped once into the range from -pi to
// pi.
float Angle_WrappedDifference(float target, float current);
