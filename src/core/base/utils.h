#pragma once

// Holds the small macros that every module uses: printf format checks,
// array sizes, MIN, MAX and CLAMP.

// Marks a function that takes a printf-style format at parameter fmt_ and
// its arguments from parameter args_, so that the compiler checks them.
#if defined(__MINGW32__)
    #define PRINTF_FORMAT(fmt_, args_) [[gnu::format(gnu_printf, fmt_, args_)]]
#else
    #define PRINTF_FORMAT(fmt_, args_) [[gnu::format(printf, fmt_, args_)]]
#endif

// Expands to with_args_ when any argument follows no_args_, else to
// no_args_: for macros that pick one of two functions by whether
// arguments follow.
#define PICK_BY_ARGS(with_args_, no_args_, ...)                                \
    PICK_FIRST_(__VA_OPT__(with_args_, ) no_args_, )
#define PICK_FIRST_(first_, ...) first_

// Returns the number of elements of an array. The argument must be an array,
// not a pointer.
#define ARRAY_SIZE(array_) (sizeof(array_) / sizeof((array_)[0]))

// Return the smaller and the larger of two values. Each argument is evaluated
// twice.
#define MIN(a_, b_) ((a_) <= (b_) ? (a_) : (b_))
#define MAX(a_, b_) ((a_) >= (b_) ? (a_) : (b_))

// Return x_ held within lo_ and hi_.
#define CLAMP(x_, lo_, hi_) MIN(MAX((x_), (lo_)), (hi_))
