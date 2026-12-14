// Registrations selected by ID must retain independent callback targets.
#include <stdint.h>
#include <stdio.h>

#define LIND_V2_GRATE_ERR ((int32_t)(-0x1FFF0003))
#define TAG "[Cage|gate5-retained-callback-review-independent]"

static int observed = 0;

static void handler_a(int v) {
    observed = v;
}

static void handler_b(int v) {
    observed = v + 1000;
}

extern int32_t register_independent(int32_t id, void (*handler)(int));
extern int32_t trigger_independent(int32_t id);

int main(void) {
    if (register_independent(0, handler_a) == LIND_V2_GRATE_ERR) {
        fprintf(stderr, TAG " FAIL: registering handler_a (id=0) was rejected\n");
        return 1;
    }
    if (register_independent(1, handler_b) == LIND_V2_GRATE_ERR) {
        fprintf(stderr, TAG " FAIL: registering handler_b (id=1) was rejected\n");
        return 1;
    }

    observed = 0;
    if (trigger_independent(0) != 0 || observed != 301) {
        fprintf(stderr,
                TAG " FAIL: handler_a (id=0) did not run after handler_b was registered "
                "(observed=%d) -- both ids may have collapsed onto a single slot\n",
                observed);
        return 1;
    }

    observed = 0;
    if (trigger_independent(1) != 0 || observed != 1302) {
        fprintf(stderr, TAG " FAIL: handler_b (id=1) did not run (observed=%d)\n", observed);
        return 1;
    }

    printf(TAG " PASS: two retained handlers registered through the same function at "
               "different ids remained independently invocable\n");
    return 0;
}
