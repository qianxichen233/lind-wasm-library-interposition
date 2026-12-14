// With one proxy slot, a later allocation failure must restore the earlier binding.
#include <stdint.h>
#include <stdio.h>

#define LIND_V2_GRATE_ERR ((int32_t)(-0x1FFF0003))
#define NO_HANDLER_REGISTERED ((int32_t)-1)
#define TAG "[Cage|gate5-retained-callback-review-rollback]"

static int observed = 0;

static void handler_a1(int v) {
    observed = v;
}

static void handler_a2(int v) {
    observed = v + 1000;
}

static void handler_c1(int v) {
    observed = v + 2000;
}

extern int32_t register_ab(void (*a)(int), void (*b)(int));
extern int32_t trigger_ab(int32_t which);

int main(void) {
    if (register_ab(handler_a1, (void (*)(int))0) != 0) {
        fprintf(stderr, TAG " FAIL: first registration was rejected\n");
        return 1;
    }

    observed = 0;
    if (trigger_ab(0) != 0 || observed != 201) {
        fprintf(stderr, TAG " FAIL: handler_a1 did not run (observed=%d)\n", observed);
        return 1;
    }
    if (trigger_ab(1) != NO_HANDLER_REGISTERED) {
        fprintf(stderr, TAG " FAIL: argument 1 reports a handler before one was ever installed\n");
        return 1;
    }

    int32_t ret = register_ab(handler_a2, handler_c1);
    if (ret != LIND_V2_GRATE_ERR) {
        fprintf(stderr,
                TAG " FAIL: second registration was not rejected as expected (ret=%d) -- the "
                "harness's proxy-slot cap may need adjusting\n",
                ret);
        return 1;
    }

    observed = 0;
    if (trigger_ab(0) != 0 || observed != 201) {
        fprintf(stderr,
                TAG " FAIL: argument 0's binding was not rolled back after the rejected call "
                "(observed=%d, expected 201 from handler_a1, not 1201 from handler_a2)\n",
                observed);
        return 1;
    }
    if (trigger_ab(1) != NO_HANDLER_REGISTERED) {
        fprintf(stderr,
                TAG " FAIL: argument 1 was installed despite its registering call being "
                "rejected\n");
        return 1;
    }

    printf(TAG " PASS: an earlier argument's successful rebind was rolled back when a later "
               "argument in the same call failed\n");
    return 0;
}
