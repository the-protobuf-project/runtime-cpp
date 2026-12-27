/* The ramp of ramp.h. */
#include "ramp.h"

int32_t ramp_temperature(void *user) {
    ramp *r = (ramp *)user;
    int32_t value = RAMP_BASE + (int32_t)(r->n % RAMP_SPAN);
    r->n++;
    return value;
}
