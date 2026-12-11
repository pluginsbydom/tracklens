#include "ReducedMotion.h"

#if defined (_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#endif

namespace tracklens
{
bool prefersReducedMotion()
{
#if defined (_WIN32)
    BOOL animations = TRUE;
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) != FALSE && animations == FALSE;
#else
    return false;
#endif
}
}
