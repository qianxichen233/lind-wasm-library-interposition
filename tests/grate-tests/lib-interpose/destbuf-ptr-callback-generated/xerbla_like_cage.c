// Verify counted input, INOUT copy-back, separate shadows and scalar forwarding.
#include <stdint.h>
#include <stdio.h>

static int ran = 0;
static int name_ok = 0;
static int code_ok = 0;
static int disjoint_ok = 0;

static void handler(const char *name, int32_t *code, int32_t name_length) {
    ran = 1;
    if (name_length != 17) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: name_length=%d, expected 17\n",
               name_length);
        return;
    }
    name_ok = 1;
    for (int32_t k = 0; k < name_length; k++) {
        uint8_t expected = (uint8_t)(k * 2);
        if ((uint8_t)name[k] != expected) {
            printf("[Cage|destbuf-ptr-callback-generated] FAIL: name[%d]=%u, expected %u\n",
                   k, (uint8_t)name[k], expected);
            name_ok = 0;
            return;
        }
    }
    code_ok = (*code == -1);
    if (!code_ok) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: code's initial IN value is %d, "
               "expected -1\n",
               *code);
        return;
    }
    // Distinct library buffers need distinct destination regions.
    uintptr_t name_addr = (uintptr_t)name;
    uintptr_t code_addr = (uintptr_t)code;
    disjoint_ok = (code_addr >= name_addr + 17) || (name_addr >= code_addr + 4);
    if (!disjoint_ok) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: name [%#lx, %#lx) and code "
               "[%#lx, %#lx) overlap\n",
               (unsigned long)name_addr, (unsigned long)(name_addr + 17),
               (unsigned long)code_addr, (unsigned long)(code_addr + 4));
        return;
    }
    // The library checks its original code after this callback returns.
    *code = 999;
}

extern int32_t library_call_xerbla_like(int32_t mode,
                                         void (*handler)(const char *, int32_t *, int32_t));

int main(void) {
    int32_t ret = library_call_xerbla_like(1, handler);
    if (!ran) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: handler never ran\n");
        return 1;
    }
    if (!name_ok || !code_ok || !disjoint_ok) {
        return 1;
    }
    if (ret != 0) {
        printf("[Cage|destbuf-ptr-callback-generated] FAIL: unexpected rejection (ret=%d)\n",
               ret);
        return 1;
    }
    printf("[Cage|destbuf-ptr-callback-generated] PASS: counted IN buffer, INOUT scalar "
           "pointee, disjoint reservations, and outer argument forwarding all verified\n");
    return 0;
}
