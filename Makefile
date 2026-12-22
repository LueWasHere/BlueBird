CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc
objects := $(filter-out build/cli/bbvm.o,$(patsubst src/%.c,build/%.o,$(wildcard src/*/*.c)))
runner := build/cli/bbvm.o build/cli/image.o build/bytecode/image.o build/bytecode/verify.o build/vm/slots.o build/vm/scalar.o build/vm/objects.o build/vm/members.o
.PHONY: all test clean sanitize
all: build/bluebird build/bbvm
build/bbvm: $(runner)
	$(CC) $(LDFLAGS) $^ -o $@
build/bluebird: $(objects)
	$(CC) $(LDFLAGS) $^ -o $@
build/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
build/value-test: tests/unit/value.c build/runtime/value.o build/runtime/heap.o build/diagnostics/error.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@
build/heap-test: tests/unit/heap.c build/runtime/value.o build/runtime/heap.o build/diagnostics/error.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@
.PHONY: bytecode-fixtures bytecode-conformance
bytecode-fixtures: all
	python3 tests/bytecode/conformance.py
bytecode-conformance: bytecode-fixtures
	python3 tests/bytecode/conformance.py --vm

test: bytecode-conformance all build/value-test build/heap-test
	build/heap-test
	build/value-test
	python3 tests/run.py --strict
	python3 tests/phase2.py
sanitize:
	$(MAKE) clean
	$(MAKE) BB_SANITIZED=1 CFLAGS="-g -O1 -fsanitize=address,undefined -fno-pie" LDFLAGS="-fsanitize=address,undefined -no-pie" test
clean:
	rm -rf build
-include $(objects:.o=.d) build/cli/bbvm.d
