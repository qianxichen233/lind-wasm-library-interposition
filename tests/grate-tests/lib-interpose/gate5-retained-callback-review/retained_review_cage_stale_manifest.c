// Adapter signature rejection must restore the previously registered callback.
#include <stdint.h>
#include <stdio.h>

#define LIND_V2_GRATE_ERR ((int32_t)(-0x1FFF0003))
#define TAG "[Cage|gate5-retained-callback-review-stale-manifest]"

static int observed = 0;

static void handler_a1(int v) {
    observed = v;
}

static void handler_a2(int v) {
    observed = v + 1000;
}

extern int32_t register_ab(void (*a)(int), void (*b)(int));
extern int32_t register_ab_corrupt(void (*a)(int), void (*b)(int), int32_t extra);
extern int32_t trigger_ab(int32_t which);

int main(void) {
    if (register_ab(handler_a1, (void (*)(int))0) != 0) {
        fprintf(stderr, TAG " FAIL: initial registration was rejected\n");
        return 1;
    }

    observed = 0;
    if (trigger_ab(0) != 0 || observed != 201) {
        fprintf(stderr, TAG " FAIL: handler_a1 did not run (observed=%d)\n", observed);
        return 1;
    }

    int32_t ret = register_ab_corrupt(handler_a2, (void (*)(int))0, 0);
    if (ret != LIND_V2_GRATE_ERR) {
        fprintf(stderr,
                TAG " FAIL: the call under the mismatched manifest was not rejected (ret=%d)\n",
                ret);
        return 1;
    }

    observed = 0;
    if (trigger_ab(0) != 0 || observed != 201) {
        fprintf(stderr,
                TAG " FAIL: argument 0's binding was not rolled back after adapter "
                "resolution rejected the call (observed=%d, expected 201 from handler_a1, "
                "not 1201 from handler_a2)\n",
                observed);
        return 1;
    }

    printf(TAG " PASS: a rebind that succeeded before adapter resolution rejected the call "
               "was rolled back\n");
    return 0;
}
