CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc
objects := $(filter-out build/cli/bbvm.o,$(patsubst src/%.c,build/%.o,$(wildcard src/*/*.c)))
engine := build/bytecode/image.o build/bytecode/verify.o build/vm/files.o build/vm/slots.o build/vm/scalar.o build/vm/objects.o build/vm/members.o
runner := build/cli/bbvm.o build/cli/image.o $(engine)
.PHONY: all test clean sanitize
all: build/bluebird build/bbvm
build/bbvm: $(runner)
	$(CC) $(LDFLAGS) $^ -o $@
build/bluebird: $(objects)
	$(CC) $(LDFLAGS) $^ -o $@
build/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
build/%-test: tests/unit/%.c $(engine)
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
	python3 tests/modules.py
	python3 tests/stdlib.py
	python3 tests/bytecode/callables.py
sanitize:
	$(MAKE) clean
	$(MAKE) BB_SANITIZED=1 CFLAGS="-g -O1 -fsanitize=address,undefined -fno-pie" LDFLAGS="-fsanitize=address,undefined -no-pie" test
clean:
	rm -rf build
-include $(objects:.o=.d) build/cli/bbvm.d
