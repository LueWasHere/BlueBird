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
    // Trace a cycle constructed directly through the runtime.
    root.object->items[0] = root;
    mark(root);
    freed = sweep();
    assert(freed == 1);
    assert(root.object->items[0].object == root.object);
    freed = sweep();
    assert(freed == 1);
    heap_shutdown();
}
