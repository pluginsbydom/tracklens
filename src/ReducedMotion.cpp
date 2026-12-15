#include "ReducedMotion.h"

#if defined (_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#elif defined (__APPLE__)
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace tracklens
{
bool prefersReducedMotion()
{
#if defined (_WIN32)
    BOOL animations = TRUE;
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) != FALSE && animations == FALSE;
#elif defined (__APPLE__)
    const auto workspace = reinterpret_cast<id (*) (Class, SEL)> (objc_msgSend) (
        objc_getClass ("NSWorkspace"), sel_registerName ("sharedWorkspace"));
    const auto reduced = reinterpret_cast<BOOL (*) (id, SEL)> (objc_msgSend) (
        workspace, sel_registerName ("accessibilityDisplayShouldReduceMotion"));
    return reduced;
#else
    return false;
#endif
}
}
