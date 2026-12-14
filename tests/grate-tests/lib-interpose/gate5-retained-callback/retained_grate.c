// Retained singleton setter and trigger adapters. Callback indices belong to one worker.
#include <lind_syscall.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdint.h>

#define NO_HANDLER_REGISTERED ((int32_t)-1)

static void (*stored_handler)(int) = 0;

__attribute__((export_name("__lind_v2_adapter_library_call_register")))
int32_t __lind_v2_adapter_library_call_register(uint64_t source_cage, uint64_t grate_cage,
                                                  int32_t callback_tableidx) {
    (void)source_cage;
    (void)grate_cage;
    stored_handler = (void (*)(int))(uintptr_t)callback_tableidx;
    return 0;
}

__attribute__((export_name("__lind_v2_adapter_library_call_trigger")))
int32_t __lind_v2_adapter_library_call_trigger(uint64_t source_cage, uint64_t grate_cage) {
    (void)source_cage;
    (void)grate_cage;
    if (!stored_handler) {
        return NO_HANDLER_REGISTERED;
    }
    stored_handler(99);
    return 0;
}

__attribute__((export_name("__lind_v2_manifest_version")))
int __lind_v2_manifest_version(void) {
    return 1;
}

int64_t pass_fptr_to_wt(uint64_t fn_ptr_uint, uint64_t cageid, uint64_t arg1,
                         uint64_t arg1cage, uint64_t arg2, uint64_t arg2cage,
                         uint64_t arg3, uint64_t arg3cage, uint64_t arg4,
                         uint64_t arg4cage, uint64_t arg5, uint64_t arg5cage,
                         uint64_t arg6, uint64_t arg6cage) {
    (void)fn_ptr_uint;
    (void)cageid;
    (void)arg1;
    (void)arg1cage;
    (void)arg2;
    (void)arg2cage;
    (void)arg3;
    (void)arg3cage;
    (void)arg4;
    (void)arg4cage;
    (void)arg5;
    (void)arg5cage;
    (void)arg6;
    (void)arg6cage;
    fprintf(stderr, "[gate5-retained-callback-grate] FAIL: pass_fptr_to_wt reached (should be unreachable)\n");
    __builtin_trap();
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <app> [args...]\n", argv[0]);
        __builtin_trap();
    }
    int grateid = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        __builtin_trap();
    }
    if (pid == 0) {
        int cageid = getpid();
        int r1 = register_lib_handler_v2(cageid, "env", "library_call_register", grateid,
                                          "__lind_v2_adapter_library_call_register",
                                          "1:i:i:0@i@@R@1@same_thread_only@1");
        int r2 = register_lib_handler_v2(cageid, "env", "library_call_trigger", grateid,
                                          "__lind_v2_adapter_library_call_trigger", "1::i");
        if (r1 != 0 || r2 != 0) {
            fprintf(stderr, "[gate5-retained-callback-grate] register failed: r1=%d r2=%d\n", r1, r2);
            __builtin_trap();
        }
        fprintf(stderr, "[gate5-retained-callback-grate] registered 2/2 handlers\n");
        if (execv(argv[1], &argv[1]) == -1) {
            perror("execv");
            __builtin_trap();
        }
    }
    int status;
    while (wait(&status) > 0) {
    }
    int ce = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    fprintf(stderr, "[gate5-retained-callback-grate] app exited %d\n", ce);
    return ce == 0 ? 0 : 1;
}
