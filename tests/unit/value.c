#include "runtime/value.h"
int main(void) {
    check(U8, (Value){.type=INT, .number=255}, 1);
    check(I32, (Value){.type=INT, .number=INT32_MIN}, 1);
    check(U32, (Value){.type=INT, .number=UINT32_MAX}, 1);
    return 0;
}
