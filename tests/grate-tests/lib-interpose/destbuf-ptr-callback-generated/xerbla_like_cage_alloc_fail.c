// An undersized destination arena must reject before the callback runs.
#include <stdint.h>
#include <stdio.h>

static int ran = 0;

static void handler(const char *name, int32_t *code, int32_t name_length) {
    (void)name;
    (void)code;
    (void)name_length;
    ran = 1;
}

extern int32_t library_call_xerbla_like(int32_t mode,
                                         void (*handler)(const char *, int32_t *, int32_t));

int main(void) {
    int32_t ret = library_call_xerbla_like(1, handler);
    if (ran) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: handler ran despite the "
               "undersized arena\n");
        return 1;
    }
    if (ret == 0) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: expected rejection, call "
               "succeeded\n");
        return 1;
    }
    printf("[Cage|destbuf-ptr-callback-generated] PASS: allocation failure rejected "
           "cleanly, ret=%d\n",
           ret);
    return 0;
}
