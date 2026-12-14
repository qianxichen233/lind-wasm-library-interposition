// Dynamic symbols for strict interposition; these fallback bodies must not run.
#include <stdint.h>

int32_t register_ab(void (*a)(int), void (*b)(int)) {
    (void)a;
    (void)b;
    return 0;
}

int32_t trigger_ab(int32_t which) {
    (void)which;
    return 0;
}

int32_t register_mixed(void (*during)(int), void (*retained)(int)) {
    (void)during;
    (void)retained;
    return 0;
}

int32_t trigger_mixed(void) {
    return 0;
}

int32_t register_independent(int32_t id, void (*handler)(int)) {
    (void)id;
    (void)handler;
    return 0;
}

int32_t trigger_independent(int32_t id) {
    (void)id;
    return 0;
}

int32_t register_ab_corrupt(void (*a)(int), void (*b)(int), int32_t extra) {
    (void)a;
    (void)b;
    (void)extra;
    return 0;
}
