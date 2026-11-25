// Three additional durations, expressed in whole frames (constant-initialized to avoid .init_array).
#ifndef REL_FRAMEWORK_FRAME_DURATIONS_H
#define REL_FRAMEWORK_FRAME_DURATIONS_H

#include "REL/framework/frame_time.h"

// These three initialized values are never read.
static int twoSeconds = (int)(60 * 2L);
static int threeAndHalfSecondsA = (int)(60 * 3.5);
static int threeAndHalfSecondsB = (int)(60 * 3.5);

#endif
