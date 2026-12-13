// Library fixture: mode selects input bytes; the local code verifies copy-back.
#include <stdint.h>

int32_t library_call_xerbla_like(int32_t mode, void (*handler)(void *, void *, int32_t)) {
    if (!handler) {
        return 0;
    }
    char name[17];
    for (int k = 0; k < 17; k++) {
        name[k] = (char)(mode == 1 ? (k * 2) : k);
    }
    int32_t code = -1;
    handler(name, &code, 17);
    if (code != 999) {
        return -777;
    }
    return 0;
}
