CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc -Iinclude
objects := $(filter-out build/cli/bbvm.o,$(patsubst src/%.c,build/%.o,$(wildcard src/*/*.c)))
engine := build/bytecode/linkage.o build/extensions/runtime.o build/extensions/registry.o build/bytecode/image.o build/bytecode/verify.o build/vm/files.o build/vm/slots.o build/vm/scalar.o build/vm/objects.o build/vm/members.o
metadata := build/compiler/manifest.o build/parser/parser.o build/lexer/lexer.o build/runtime/class.o build/runtime/value.o build/core/storage.o build/diagnostics/error.o
runner := build/cli/bbvm.o build/cli/image.o build/cli/loader.o build/extensions/library.o $(metadata) $(engine)
.PHONY: all test clean sanitize docs-test
all: build/bluebird build/bbvm
build/bbvm: $(runner)
	$(CC) $(LDFLAGS) $^ -ldl -pthread -o $@
build/bluebird: $(objects)
	$(CC) $(LDFLAGS) $^ -ldl -pthread -o $@
build/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
build/provider.o: tests/extensions/provider.c
	@mkdir -p $(@D)
	$(CC) -Iinclude -pthread $(CFLAGS) -MMD -MP -c $< -o $@
build/extension-errors.bbc: tests/extensions/errors.bb build/bluebird
	build/bluebird build $< -o $@
build/extensions-test: tests/unit/extensions.c build/provider.o $(engine) | build/extension-errors.bbc
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -ldl -pthread -o $@
-include build/provider.d
build/%-test: tests/unit/%.c $(engine)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -ldl -pthread -o $@
.PHONY: bytecode-fixtures bytecode-conformance
bytecode-fixtures: all
	python3 tests/bytecode/conformance.py
bytecode-conformance: bytecode-fixtures
	python3 tests/bytecode/conformance.py --vm

docs-test: all
	python3 tests/docs.py

test: docs-test bytecode-conformance all build/value-test build/file_limits-test build/resources-test build/heap-test build/extensions-test build/linkage-test build/sample.so build/missing.so build/callbacks.so build/contracts.so build/box.so build/packet.so net testlib testenv
	build/heap-test
	build/file_limits-test
	build/resources-test
	build/extensions-test
	build/value-test
	python3 tests/run.py --strict
	python3 tests/phase2.py
	python3 tests/modules.py
	python3 tests/stdlib.py
	python3 tests/bytecode/file_io.py
	python3 tests/bytecode/packed.py
	python3 tests/bytecode/callables.py
	python3 tests/bytecode/linkage.py
	python3 tests/bytecode/dynamic.py
	python3 tests/bytecode/callbacks.py
	python3 tests/bytecode/contracts.py
	python3 tests/bytecode/resources.py
	python3 tests/bytecode/native_bytes.py
	python3 tests/bytecode/network.py
	python3 tests/bytecode/http.py
	python3 tests/bytecode/http_client.py
	python3 tests/bytecode/http_server.py
	python3 tests/bytecode/tls.py
	python3 tests/bytecode/testlib.py
	python3 tests/bytecode/test_discovery.py
	python3 tests/bytecode/test_environment.py
	$(MAKE) test-selfhosted
	python3 tests/sdk.py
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

build/callbacks.so: tests/extensions/callbacks.c include/bluebird.h
	@mkdir -p build
	$(CC) -Iinclude $(CFLAGS) -fPIC -shared $< -o $@

PREFIX ?= /usr/local
sdk_prefix = $(DESTDIR)$(PREFIX)
sdk_share = $(sdk_prefix)/share/bluebird
vector = bluebird/examples/vector
.PHONY: install-sdk
install-sdk: all
	install -d "$(sdk_prefix)/bin" "$(sdk_prefix)/include" "$(sdk_share)/std" \
	    "$(sdk_share)/docs" "$(sdk_share)/examples/vector/vector"
	install -m 755 build/bluebird build/bbvm "$(sdk_prefix)/bin/"
	install -m 644 include/bluebird.h include/bluebird_abi.h "$(sdk_prefix)/include/"
	install -m 644 bluebird/std/*.bb "$(sdk_share)/std/"
	install -m 644 LICENSE "$(sdk_share)/"
	install -m 644 docs/extensions/sdk.md "$(sdk_share)/docs/"
	install -m 644 $(vector)/Makefile $(vector)/main.bb "$(sdk_share)/examples/vector/"
	install -m 644 $(vector)/vector/bluebird.toml $(vector)/vector/provider.c \
	    $(vector)/vector/vector.bb $(vector)/vector/vector.bbi "$(sdk_share)/examples/vector/vector/"

build/contracts.so: tests/extensions/contracts.c include/bluebird.h
	@mkdir -p build
	$(CC) -Iinclude $(CFLAGS) -fPIC -shared $< -o $@

build/box_exports.h: build/bluebird tests/extensions/box/box.bbi tests/extensions/box/bluebird.toml
	build/bluebird sdk generate tests/extensions/box > $@.tmp && mv $@.tmp $@
build/box.so: tests/extensions/box/provider.c build/box_exports.h include/bluebird.h include/bluebird_abi.h
	$(CC) -Iinclude -Ibuild $(CFLAGS) -fPIC -shared $< -o $@

build/packet_exports.h: build/bluebird tests/extensions/packet/packet.bbi tests/extensions/packet/bluebird.toml
	build/bluebird sdk generate tests/extensions/packet > $@.tmp && mv $@.tmp $@
build/packet.so: tests/extensions/packet/provider.c build/packet_exports.h include/bluebird.h include/bluebird_abi.h
	$(CC) $(CFLAGS) -Iinclude -Ibuild -fPIC -shared $< -o $@

build/net_exports.h: build/bluebird bluebird/packages/net/net.bbi bluebird/packages/net/bluebird.toml
	build/bluebird sdk generate bluebird/packages/net > $@.tmp && mv $@.tmp $@
OPENSSL_CFLAGS ?= $(shell pkg-config --cflags openssl)
OPENSSL_LIBS ?= $(shell pkg-config --libs openssl)
build/net.so: bluebird/packages/net/provider.c build/net_exports.h include/bluebird.h
	$(CC) -Iinclude -Ibuild $(OPENSSL_CFLAGS) $(CFLAGS) -fPIC -shared $< -o $@ $(OPENSSL_LIBS)

build/loopback-test-peer: tests/network/loopback_peer.c | build
	$(CC) $(CPPFLAGS) $(OPENSSL_CFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(OPENSSL_LIBS)

.PHONY: net
net: build/net.so
	install -d build/packages/net
	install -m 644 bluebird/packages/net/bluebird.toml bluebird/packages/net/net.bbi build/packages/net/
	install -m 755 build/net.so build/packages/net/
	install -m 644 bluebird/packages/http.bb bluebird/packages/http_client.bb bluebird/packages/http_server.bb build/packages/

.PHONY: testlib
testlib:
	install -d build/packages
	install -m 644 bluebird/packages/testlib.bb build/packages/

build/testenv_exports.h: build/bluebird bluebird/packages/testenv/testenv.bbi bluebird/packages/testenv/bluebird.toml
	build/bluebird sdk generate bluebird/packages/testenv > $@.tmp && mv $@.tmp $@
build/testenv.so: bluebird/packages/testenv/provider.c build/testenv_exports.h include/bluebird.h
	$(CC) -Iinclude -Ibuild $(CFLAGS) -fPIC -shared $< -o $@
.PHONY: testenv
testenv: build/testenv.so
	install -d build/packages/testenv
	install -m 644 bluebird/packages/testenv/bluebird.toml bluebird/packages/testenv/testenv.bbi build/packages/testenv/
	install -m 755 build/testenv.so build/packages/testenv/

SELFTEST_TIMEOUT_MS ?= 30000
export SELFTEST_FILTER ?=
.PHONY: test-selfhosted
test-selfhosted: all testlib testenv net build/packet.so build/box.so build/sample.so build/missing.so build/callbacks.so build/loopback-test-peer build/linkage-test build/contracts.so
	@set -e; work=$$(mktemp -d build/selftest.XXXXXXXX); \
	trap 'rm -rf -- "$$work"' EXIT; \
	install -m 644 tests/selftest/*.bb build/packages/testlib.bb "$$work/"; \
	cp -R build/packages/testenv "$$work/"; \
	build/bluebird test "$$work" --timeout-ms $(SELFTEST_TIMEOUT_MS) --filter "$$SELFTEST_FILTER"

.PHONY: test-cross-compiler
test-cross-compiler: all testlib testenv
	@set -e; work=$$(mktemp -d build/cross-compiler.XXXXXXXX); \
	trap 'rm -rf -- "$$work"' EXIT; \
	install -m 644 tests/cross_compiler/compare.bb tests/selftest/runtime_trace.bb build/packages/testlib.bb "$$work/"; \
	cp -R build/packages/testenv "$$work/"; \
	build/bluebird "$$work/compare.bb"
