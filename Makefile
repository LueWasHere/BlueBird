CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc -Iinclude
objects := $(filter-out build/cli/bbvm.o,$(patsubst src/%.c,build/%.o,$(wildcard src/*/*.c)))
engine := build/bytecode/linkage.o build/extensions/runtime.o build/extensions/registry.o build/bytecode/image.o build/bytecode/verify.o build/vm/files.o build/vm/slots.o build/vm/scalar.o build/vm/objects.o build/vm/members.o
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
build/provider.o: tests/extensions/provider.c
	@mkdir -p $(@D)
	$(CC) -Iinclude -pthread $(CFLAGS) -MMD -MP -c $< -o $@
build/extension-errors.bbc: tests/extensions/errors.bb build/bluebird
	build/bluebird build $< -o $@
build/extensions-test: tests/unit/extensions.c build/provider.o $(engine) | build/extension-errors.bbc
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -pthread -o $@
-include build/provider.d
build/%-test: tests/unit/%.c $(engine)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@
.PHONY: bytecode-fixtures bytecode-conformance
bytecode-fixtures: all
	python3 tests/bytecode/conformance.py
bytecode-conformance: bytecode-fixtures
	python3 tests/bytecode/conformance.py --vm

test: bytecode-conformance all build/value-test build/heap-test build/extensions-test build/linkage-test build/sample.so build/missing.so
	build/heap-test
	build/extensions-test
	build/value-test
	python3 tests/run.py --strict
	python3 tests/phase2.py
	python3 tests/modules.py
	python3 tests/stdlib.py
	python3 tests/bytecode/callables.py
	python3 tests/bytecode/linkage.py
	python3 tests/bytecode/dynamic.py
sanitize:
	$(MAKE) clean
	$(MAKE) BB_SANITIZED=1 CFLAGS="-g -O1 -fsanitize=address,undefined -fno-pie" LDFLAGS="-fsanitize=address,undefined -no-pie" test
clean:
	rm -rf build
-include $(objects:.o=.d) build/cli/bbvm.d

build/missing.so: CPPFLAGS += -DNO_INIT
build/sample.so build/missing.so: tests/extensions/dynamic.c include/bluebird.h
	@mkdir -p build
	$(CC) $(filter -D%,$(CPPFLAGS)) -Iinclude $(CFLAGS) -fPIC -shared $< -o $@
