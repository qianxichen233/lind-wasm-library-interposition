// Adapters for rollback, mixed-lifetime and independent-callback tests.
#include <lind_syscall.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdint.h>

#define NO_HANDLER_REGISTERED ((int32_t)-1)

static void (*g_a)(int) = 0;
static void (*g_b)(int) = 0;
static void (*g_mixed)(int) = 0;
static void (*g_indep_a)(int) = 0;
static void (*g_indep_b)(int) = 0;

__attribute__((export_name("__lind_v2_adapter_register_ab")))
int32_t __lind_v2_adapter_register_ab(uint64_t source_cage, uint64_t grate_cage, int32_t a,
                                       int32_t b) {
    (void)source_cage;
    (void)grate_cage;
    g_a = (void (*)(int))(uintptr_t)a;
    if (b) {
        g_b = (void (*)(int))(uintptr_t)b;
    }
    return 0;
}

__attribute__((export_name("__lind_v2_adapter_trigger_ab")))
int32_t __lind_v2_adapter_trigger_ab(uint64_t source_cage, uint64_t grate_cage, int32_t which) {
    (void)source_cage;
    (void)grate_cage;
    void (*handler)(int) = which == 0 ? g_a : g_b;
    if (!handler) {
        return NO_HANDLER_REGISTERED;
    }
    handler(which == 0 ? 201 : 202);
    return 0;
}

__attribute__((export_name("__lind_v2_adapter_register_mixed")))
int32_t __lind_v2_adapter_register_mixed(uint64_t source_cage, uint64_t grate_cage,
                                           int32_t during, int32_t retained) {
    (void)source_cage;
    (void)grate_cage;
    void (*during_fn)(int) = (void (*)(int))(uintptr_t)during;
    during_fn(11);
    g_mixed = (void (*)(int))(uintptr_t)retained;
    return 0;
}

__attribute__((export_name("__lind_v2_adapter_trigger_mixed")))
int32_t __lind_v2_adapter_trigger_mixed(uint64_t source_cage, uint64_t grate_cage) {
    (void)source_cage;
    (void)grate_cage;
    if (!g_mixed) {
        return NO_HANDLER_REGISTERED;
    }
    g_mixed(22);
    return 0;
}

__attribute__((export_name("__lind_v2_adapter_register_independent")))
int32_t __lind_v2_adapter_register_independent(uint64_t source_cage, uint64_t grate_cage,
                                                 int32_t id, int32_t handler) {
    (void)source_cage;
    (void)grate_cage;
    if (id == 0) {
        g_indep_a = (void (*)(int))(uintptr_t)handler;
    } else {
        g_indep_b = (void (*)(int))(uintptr_t)handler;
    }
    return 0;
}

__attribute__((export_name("__lind_v2_adapter_trigger_independent")))
int32_t __lind_v2_adapter_trigger_independent(uint64_t source_cage, uint64_t grate_cage,
                                                int32_t id) {
    (void)source_cage;
    (void)grate_cage;
    void (*handler)(int) = id == 0 ? g_indep_a : g_indep_b;
    if (!handler) {
        return NO_HANDLER_REGISTERED;
    }
    handler(id == 0 ? 301 : 302);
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
    fprintf(stderr,
            "[gate5-retained-callback-review-grate] FAIL: pass_fptr_to_wt reached (should be "
            "unreachable)\n");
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
        int ok = 1;
        ok &= register_lib_handler_v2(cageid, "env", "register_ab", grateid,
                                       "__lind_v2_adapter_register_ab",
                                       "1:ii:i:0@i@@R@0@same_thread_only@1,"
                                       "1@i@@R@1@same_thread_only@1") == 0;
        ok &= register_lib_handler_v2(cageid, "env", "trigger_ab", grateid,
                                       "__lind_v2_adapter_trigger_ab", "1:i:i") == 0;
        ok &= register_lib_handler_v2(cageid, "env", "register_mixed", grateid,
                                       "__lind_v2_adapter_register_mixed",
                                       "1:ii:i:0@i@@D@0@same_thread_only,"
                                       "1@i@@R@0@same_thread_only@1") == 0;
        ok &= register_lib_handler_v2(cageid, "env", "trigger_mixed", grateid,
                                       "__lind_v2_adapter_trigger_mixed", "1::i") == 0;
        ok &= register_lib_handler_v2(cageid, "env", "register_independent", grateid,
                                       "__lind_v2_adapter_register_independent",
                                       "1:ii:i:1@i@@R@0@same_thread_only@0") == 0;
        ok &= register_lib_handler_v2(cageid, "env", "trigger_independent", grateid,
                                       "__lind_v2_adapter_trigger_independent", "1:i:i") == 0;
        ok &= register_lib_handler_v2(cageid, "env", "register_ab_corrupt", grateid,
                                       "__lind_v2_adapter_register_ab",
                                       "1:iii:i:0@i@@R@0@same_thread_only@1,"
                                       "1@i@@R@1@same_thread_only@1") == 0;
        if (!ok) {
            fprintf(stderr, "[gate5-retained-callback-review-grate] a registration failed\n");
            __builtin_trap();
        }
        fprintf(stderr, "[gate5-retained-callback-review-grate] registered 7/7 handlers\n");
        if (execv(argv[1], &argv[1]) == -1) {
            perror("execv");
            __builtin_trap();
        }
    }
    int status;
    while (wait(&status) > 0) {
    }
    int ce = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    fprintf(stderr, "[gate5-retained-callback-review-grate] app exited %d\n", ce);
    return ce == 0 ? 0 : 1;
}
