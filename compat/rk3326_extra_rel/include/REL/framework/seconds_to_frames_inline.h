// The frame-time conversion as an inline template.
#ifndef REL_FRAMEWORK_SECONDS_TO_FRAMES_INLINE_H
#define REL_FRAMEWORK_SECONDS_TO_FRAMES_INLINE_H

#ifndef MP6_SECONDS_TO_FRAMES_DEFINED
#define MP6_SECONDS_TO_FRAMES_DEFINED
// Converts seconds to frames at sixty frames per second.
template <class Time> inline Time secondsToFrames(Time seconds)
{
    return 60 * seconds;
}
#endif

#endif
