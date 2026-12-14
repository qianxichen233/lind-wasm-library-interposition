// Passing the same function with D and R lifetimes must retain the R endpoint.
#include <stdint.h>
#include <stdio.h>

#define LIND_V2_GRATE_ERR ((int32_t)(-0x1FFF0003))
#define TAG "[Cage|gate5-retained-callback-review-mixed]"

static int observed = 0;

static void shared_handler(int v) {
    observed = v;
}

extern int32_t register_mixed(void (*during)(int), void (*retained)(int));
extern int32_t trigger_mixed(void);

int main(void) {
    observed = 0;
    int32_t ret = register_mixed(shared_handler, shared_handler);
    if (ret == LIND_V2_GRATE_ERR) {
        fprintf(stderr, TAG " FAIL: registration was rejected\n");
        return 1;
    }
    if (observed != 11) {
        fprintf(stderr,
                TAG " FAIL: the during_call argument did not run synchronously during "
                "registration (observed=%d)\n",
                observed);
        return 1;
    }

    observed = 0;
    ret = trigger_mixed();
    if (ret != 0 || observed != 22) {
        fprintf(stderr,
                TAG " FAIL: the retained argument did not run on a later, separate call "
                "(ret=%d observed=%d) -- it may have been satisfied by the during_call "
                "argument's ephemeral slot instead of its own\n",
                ret, observed);
        return 1;
    }

    printf(TAG " PASS: the retained argument survived past the call even though the same "
               "raw pointer was also passed as a during_call argument in that call\n");
    return 0;
}
