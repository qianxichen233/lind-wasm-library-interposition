// Supplies the dynamic symbol; strict interposition routes calls to the grate.
#include <stdint.h>

int32_t library_call_xerbla_like(int32_t mode, void (*handler)(const char *, int32_t *, int32_t)) {
    (void)mode;
    (void)handler;
    return 0;
}
