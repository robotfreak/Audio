// The Audio System Design Tool adds #include <SerialFlash.h> to every export.
// Playing from serial flash is not supported on the Pico 2, so this file only
// satisfies the include. It passes on to the real library if that is available.
#pragma once

#if __has_include_next(<SerialFlash.h>)
#include_next <SerialFlash.h>
#endif
