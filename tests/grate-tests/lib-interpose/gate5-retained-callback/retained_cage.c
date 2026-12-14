// Verify retention, replacement, NULL reset and missing-source rejection with one slot.
// A forked child cannot enter the parent callback while the parent waits outside dispatch.
#include <stdint.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

#define LIND_V2_GRATE_ERR ((int32_t)(-0x1FFF0003))
#define TAG "[Cage|gate5-retained-callback]"

static int observed = 0;

static void handler1(int value) {
    observed = value;
}

static void handler2(int value) {
    observed = value + 1000;
}

extern int32_t library_call_register(void (*callback)(int));
extern int32_t library_call_trigger(void);

int main(void) {
    if (library_call_register(handler1) == LIND_V2_GRATE_ERR) {
        fprintf(stderr, TAG " FAIL: registering handler1 was rejected\n");
        return 1;
    }

    observed = 0;
    int32_t ret = library_call_trigger();
    if (ret != 0 || observed != 99) {
        fprintf(stderr, TAG " FAIL: handler1 did not run via the retained proxy (ret=%d observed=%d)\n",
                ret, observed);
        return 1;
    }

    if (library_call_register(handler2) == LIND_V2_GRATE_ERR) {
        fprintf(stderr, TAG " FAIL: replacing with handler2 was rejected\n");
        return 1;
    }
    observed = 0;
    ret = library_call_trigger();
    if (ret != 0 || observed != 1099) {
        fprintf(stderr, TAG " FAIL: handler2 did not run after replacement (ret=%d observed=%d)\n",
                ret, observed);
        return 1;
    }
    printf(TAG " replacement rebinds in place, observed=%d\n", observed);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    if (pid == 0) {
        int32_t child_ret = library_call_trigger();
        if (child_ret != LIND_V2_GRATE_ERR) {
            fprintf(stderr,
                    TAG " FAIL: child: trigger with no active source frame did not reject "
                    "cleanly (ret=%d)\n",
                    child_ret);
            return 1;
        }
        printf(TAG " PASS: child: no-active-frame invocation rejected cleanly\n");
        return 0;
    }

    int status = 0;
    waitpid(pid, &status, 0);
    int child_rc = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    if (child_rc != 0) {
        fprintf(stderr, TAG " FAIL: child exited %d\n", child_rc);
        return 1;
    }

    if (library_call_register((void (*)(int))0) == LIND_V2_GRATE_ERR) {
        fprintf(stderr, TAG " FAIL: NULL reset was rejected\n");
        return 1;
    }
    observed = -1;
    ret = library_call_trigger();
    if (ret == 0) {
        fprintf(stderr, TAG " FAIL: trigger ran a handler after NULL reset (observed=%d)\n", observed);
        return 1;
    }

    printf(TAG
           " PASS: retained install, replacement, no-active-frame rejection, and NULL reset "
           "all verified\n");
    return 0;
}
