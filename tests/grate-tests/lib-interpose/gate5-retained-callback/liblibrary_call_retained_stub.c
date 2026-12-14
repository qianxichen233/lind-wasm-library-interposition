// Dynamic symbols for strict interposition; these fallback bodies must not run.
#include <stdint.h>

int32_t library_call_register(void (*callback)(int)) {
    (void)callback;
    return 0;
}

int32_t library_call_trigger(void) {
    return 0;
}
