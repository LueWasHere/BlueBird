#include <assert.h>
#include "vm/slots.h"

int main(void) {
    BBImage b = {0};
    Scalar byte = bb_constrain(&b, 6, (Scalar){.type=SIGNED, .i=255});
    Scalar low = bb_constrain(&b, 4, (Scalar){.type=SIGNED, .i=INT32_MIN});
    Scalar high = bb_constrain(&b, 8, (Scalar){.type=SIGNED, .i=UINT32_MAX});
    assert(byte.type == UNSIGNED && byte.u == 255);
    assert(low.type == SIGNED && low.i == INT32_MIN);
    assert(high.type == UNSIGNED && high.u == UINT32_MAX);
}
