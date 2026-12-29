#include <assert.h>
#include <string.h>
#include "vm/slots.h"

static Scalar string(BBImage *b) {
    Scalar left = {.type=STRING, .length=4, .text=(const unsigned char *)"blue"};
    Scalar right = {.type=STRING, .length=4, .text=(const unsigned char *)"bird"};
    return bb_concat(b, left, right);
}

static Scalar list(BBImage *b, Scalar item) {
    Scalar v = {.type=LIST, .length=1, .owned=1, .object=bb_object(b, 1, 0)};
    v.object->items[0] = item;
    return v;
}

int main(void) {
    BBImage b = {.globals=1, .threshold=65536};
    Scalar child = string(&b);
    Scalar root = list(&b, child);
    while (b.live < b.threshold) string(&b);
    assert(bb_collect(&b, NULL, &root) > 0);
    assert(b.live < b.threshold);
    assert(root.object->items[0].object == child.object);
    assert(memcmp(bb_bytes(root.object->items[0]), "bluebird", 8) == 0);
    size_t live = b.live;
    assert(live > 0);
    for (int round = 0; round < 100; round++) {
        for (int j = 0; j < 1000; j++) list(&b, string(&b));
        assert(bb_collect(&b, NULL, &root) == 2000);
        assert(b.live == live);
    }
    // Trace a cycle constructed directly through the runtime.
    root.object->items[0] = root;
    assert(bb_collect(&b, NULL, &root) == 1);
    assert(bb_collect(&b, NULL, NULL) == 1);
    assert(!b.live && !b.heap);
}
