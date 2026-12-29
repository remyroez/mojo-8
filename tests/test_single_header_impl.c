#include "mojo8.h"

#define MOJO8_IMPLEMENTATION
#include "mojo8.h"
#include "mojo8.h"

#if defined(MOJO8_INTERNAL) || defined(MOJO8_MAX_SCREEN_DIMENSION) || \
    defined(MOJO8_STATE_HEADER_SIZE) || defined(MOJO8_PULSE_MIN_AUDIBLE_PERIOD)
#  error "mojo8.h leaked internal implementation macros"
#endif
