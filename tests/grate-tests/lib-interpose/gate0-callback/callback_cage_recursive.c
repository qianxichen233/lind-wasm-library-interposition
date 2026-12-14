// A callback resubmits to its active grate. Verify immediate rejection,
// no inner callback execution, and successful use of the grate afterward.
//
// Compile:
//   lind-clang callback_cage_recursive.c -- -Wl,--export-table
#include <stdint.h>
#include <stdio.h>

#define LIND_V2_GRATE_ERR ((int32_t)(-0x1FFF0003))

static int observed = 0;
static int recursive_call_attempted = 0;
static int inner_callback_ran = 0;

extern int32_t library_call(void (*callback)(int));

static void inner_callback(int value) {
    (void)value;
    inner_callback_ran = 1;
}

static void recursive_callback(int value) {
    observed = value;
    recursive_call_attempted = 1;
    int32_t inner_ret = library_call(inner_callback);
    if (inner_ret != LIND_V2_GRATE_ERR) {
        printf("[Cage|gate0-callback-recursive] FAIL: recursive call into the same grate was "
               "not rejected (ret=%d)\n",
               inner_ret);
        return;
    }
    recursive_call_attempted = 2;
}

static void plain_callback(int value) {
    observed = value;
}

int main(void) {
    int32_t ret = library_call(recursive_callback);
    if (ret == LIND_V2_GRATE_ERR) {
        printf("[Cage|gate0-callback-recursive] FAIL: outer call unexpectedly rejected\n");
        return 1;
    }
    if (recursive_call_attempted != 2) {
        printf("[Cage|gate0-callback-recursive] FAIL: recursive attempt did not reach or did "
               "not pass its own rejection check (state=%d)\n",
               recursive_call_attempted);
        return 1;
    }
    if (inner_callback_ran) {
        printf("[Cage|gate0-callback-recursive] FAIL: inner_callback ran despite the rejection\n");
        return 1;
    }
    if (observed != 42) {
        printf("[Cage|gate0-callback-recursive] FAIL: observed=%d expected 42\n", observed);
        return 1;
    }

    // Rejection must leave the worker and proxy slot usable.
    observed = 0;
    int32_t ret2 = library_call(plain_callback);
    if (ret2 == LIND_V2_GRATE_ERR) {
        printf("[Cage|gate0-callback-recursive] FAIL: grate unusable after rejected recursion\n");
        return 1;
    }
    if (observed != 42) {
        printf("[Cage|gate0-callback-recursive] FAIL: recovery call observed=%d expected 42\n",
               observed);
        return 1;
    }

    printf("[Cage|gate0-callback-recursive] PASS: recursive call into the same grate rejected, "
           "grate still usable\n");
    return 0;
}
