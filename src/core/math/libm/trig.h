#pragma once

// Declares the vendored double-precision trig functions. See libm_internal.h
// for their source. Private to core/math; nothing outside it calls them.

double otm_Sin(double x);
double otm_Cos(double x);
double otm_Tan(double x);
double otm_Atan2(double y, double x);
