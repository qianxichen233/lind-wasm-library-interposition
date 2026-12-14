// A nullable NULL callback must reach the library without marshalling buffers.
#include <stdint.h>
#include <stdio.h>

extern int32_t library_call_xerbla_like(int32_t mode,
                                         void (*handler)(const char *, int32_t *, int32_t));

int main(void) {
    int32_t ret = library_call_xerbla_like(0, (void (*)(const char *, int32_t *, int32_t))0);
    if (ret != 0) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: NULL callback rejected (ret=%d)\n",
               ret);
        return 1;
    }
    printf("[Cage|destbuf-ptr-callback-generated] PASS: NULL callback accepted (nullable)\n");
    return 0;
}
