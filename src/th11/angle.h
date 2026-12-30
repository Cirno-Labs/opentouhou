#pragma once

// Normalizes the angles used by the game. Shares pure angle arithmetic
// across the script, stage and player modules.

// Normalizes value within 34 corrections across both directions. Preserves
// already-normalized signed zero.
float Angle_Normalize(float value);
