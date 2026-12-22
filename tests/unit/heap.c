#include <assert.h>
#include <string.h>
#include "runtime/heap.h"

int main(void) {
    Value child = string_new("blue", "bird", 1);
    Value root = list_new(&child, 1, 1);
    while (!collection_due()) string_new("garbage", "", 1);
    mark(root);
    size_t freed = sweep();
    assert(freed > 0);
    assert(!collection_due());
    assert(root.object->items[0].object == child.object);
    assert(strcmp(root.object->items[0].string, "bluebird") == 0);
    size_t live = heap_bytes();
    assert(live > 0);
    for (int round = 0; round < 100; round++) {
        for (int j = 0; j < 1000; j++) {
            Value temporary = string_new("discard", " me", 1);
            list_new(&temporary, 1, 1);
        }
        mark(root);
        freed = sweep();
        assert(freed == 2000);
        assert(heap_bytes() == live);
    }
    // Trace a cycle constructed directly through the runtime.
    root.object->items[0] = root;
    mark(root);
    freed = sweep();
    assert(freed == 1);
    assert(root.object->items[0].object == root.object);
    freed = sweep();
    assert(freed == 1);
    assert(heap_bytes() == 0);
    heap_shutdown();
}
