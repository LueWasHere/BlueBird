CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
override CPPFLAGS += -Isrc -Iinclude
objects := $(filter-out build/cli/bbvm.o build/bbpkg/%,$(patsubst src/%.c,build/%.o,$(wildcard src/*/*.c)))
bbpkg_objs := build/bbpkg_obj/main.o build/bbpkg_obj/sha256.o build/bbpkg_obj/zip.o build/bbpkg_obj/project.o build/bbpkg_obj/fetch.o build/bbpkg_obj/package.o
engine := build/bytecode/linkage.o build/extensions/runtime.o build/extensions/registry.o build/bytecode/image.o build/bytecode/verify.o build/vm/files.o build/vm/slots.o build/vm/scalar.o build/vm/objects.o build/vm/members.o build/vm/jit_x86_64.o
metadata := build/compiler/manifest.o build/parser/parser.o build/lexer/lexer.o build/runtime/class.o build/runtime/value.o build/core/storage.o build/diagnostics/error.o
runner := build/cli/bbvm.o build/cli/image.o build/cli/loader.o build/extensions/library.o $(metadata) $(engine)
.PHONY: all test clean sanitize docs-test
all: build/bluebird build/bbvm build/bbpkg

# Keep flag changes visible to make without touching unchanged builds.
.PHONY: FORCE
build/.flags: FORCE | build
	@$(file >$@.tmp,$(CC) | $(CPPFLAGS) | $(CFLAGS) | $(LDFLAGS))true
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

$(objects) $(bbpkg_objs) build/cli/bbvm.o build/provider.o: build/.flags
build/.openssl: FORCE | build
	@$(file >$@.tmp,$(OPENSSL_CFLAGS) | $(OPENSSL_LIBS))true
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@
build/net.so build/loopback-test-peer build/bbpkg_obj/fetch.o build/bbpkg-http-fixture: build/.openssl

ifneq ($(filter clean,$(MAKECMDGOALS)),)
ifneq ($(filter-out clean,$(MAKECMDGOALS)),)
$(error Run make clean separately before building)
endif
endif

build:
	mkdir -p $@
build/bbvm: $(runner)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -ldl -pthread -o $@
build/bluebird: $(objects)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -ldl -pthread -o $@
build/bbpkg_obj/fetch.o: src/bbpkg/fetch.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(OPENSSL_CFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
build/bbpkg_obj/%.o: src/bbpkg/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
build/bbpkg: $(bbpkg_objs)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(OPENSSL_LIBS) -o $@
build/bbpkg-test: tests/unit/bbpkg.c build/bbpkg_obj/sha256.o build/bbpkg_obj/zip.o build/bbpkg_obj/project.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@
build/bbpkg-http-fixture: tests/bbpkg/http_fixture.c | build
	$(CC) $(CPPFLAGS) $(OPENSSL_CFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(OPENSSL_LIBS)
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
bytecode-fixtures:
	$(MAKE) test-selfhosted SELFTEST_FILTER=vector_integrity

bytecode-conformance: bytecode-fixtures
	$(MAKE) test-selfhosted SELFTEST_FILTER=images
	$(MAKE) test-selfhosted SELFTEST_FILTER=test_cli

docs-test:
	$(MAKE) test-selfhosted SELFTEST_FILTER=test_docs

test: build/value-test build/file_limits-test build/resources-test build/heap-test build/extensions-test build/bbpkg-test test-selfhosted
	build/heap-test
	build/file_limits-test
	build/resources-test
	build/extensions-test
	build/value-test
	build/bbpkg-test
sanitize:
	$(MAKE) clean
	$(MAKE) BB_SANITIZED=1 SELFTEST_TIMEOUT_MS=300000 CFLAGS="-g -O1 -fsanitize=address,undefined -fno-pie" LDFLAGS="-fsanitize=address,undefined -no-pie" test
clean:
	rm -rf build
-include $(objects:.o=.d) $(bbpkg_objs:.o=.d) build/cli/bbvm.d

build/sample.so: private override CFLAGS += -fvisibility=hidden
build/missing.so: private override CPPFLAGS += -DNO_INIT
build/sample.so build/missing.so: tests/extensions/dynamic.c include/bluebird.h build/.flags
	@mkdir -p build
	$(CC) $(filter -D%,$(CPPFLAGS)) -Iinclude $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@

build/callbacks.so: tests/extensions/callbacks.c include/bluebird.h build/.flags
	@mkdir -p build
	$(CC) -Iinclude $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@

# A release packager may supply VERSION explicitly for a source archive.
VERSION ?= $(shell git describe --always --tags 2>/dev/null || echo development)
build/.version: FORCE | build
	@$(file >$@.tmp,$(VERSION))true
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

build/cli/main.o build/cli/bbvm.o build/bbpkg_obj/main.o: build/.version
build/cli/main.o build/cli/bbvm.o build/bbpkg_obj/main.o: private override CPPFLAGS += -DBLUEBIRD_VERSION='"$(VERSION)"'

PREFIX ?= /usr/local
sdk_prefix = $(DESTDIR)$(PREFIX)
sdk_share = $(sdk_prefix)/share/bluebird
vector = bluebird/examples/vector
.PHONY: install uninstall install-sdk stage-sdk
install: install-sdk
install-sdk:
	@if test "$$(id -u)" != 0; then $(MAKE) all; \
	elif ! test -x build/bluebird || ! test -x build/bbvm; then \
	    echo "Build with make all as an unprivileged user before installation." >&2; exit 1; fi
	$(MAKE) stage-sdk

# The SDK regression suite stages the active compiler without rebuilding it.
stage-sdk:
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

# Uninstall only files staged by this SDK. Keep shared directories intact.
uninstall:
	rm -f "$(sdk_prefix)/bin/bluebird" "$(sdk_prefix)/bin/bbvm" \
	    "$(sdk_prefix)/include/bluebird.h" "$(sdk_prefix)/include/bluebird_abi.h" \
	    "$(sdk_share)/LICENSE" "$(sdk_share)/docs/sdk.md" \
	    "$(sdk_share)/examples/vector/Makefile" "$(sdk_share)/examples/vector/main.bb" \
	    "$(sdk_share)/examples/vector/vector/bluebird.toml" "$(sdk_share)/examples/vector/vector/provider.c" \
	    "$(sdk_share)/examples/vector/vector/vector.bb" "$(sdk_share)/examples/vector/vector/vector.bbi"
	@for file in bluebird/std/*.bb; do rm -f "$(sdk_share)/std/$${file##*/}" || exit 1; done

build/contracts.so: tests/extensions/contracts.c include/bluebird.h build/.flags
	@mkdir -p build
	$(CC) -Iinclude $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@

build/box_exports.h: build/bluebird tests/extensions/box/box.bbi tests/extensions/box/bluebird.toml
	build/bluebird sdk generate tests/extensions/box > $@.tmp && mv $@.tmp $@
build/box.so: tests/extensions/box/provider.c build/box_exports.h include/bluebird.h include/bluebird_abi.h
	$(CC) -Iinclude -Ibuild $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@

build/packet_exports.h: build/bluebird tests/extensions/packet/packet.bbi tests/extensions/packet/bluebird.toml
	build/bluebird sdk generate tests/extensions/packet > $@.tmp && mv $@.tmp $@
build/packet.so: tests/extensions/packet/provider.c build/packet_exports.h include/bluebird.h include/bluebird_abi.h
	$(CC) $(CFLAGS) -Iinclude -Ibuild -fPIC -shared -Wl,-z,defs $< -o $@

build/net_exports.h: build/bluebird bluebird/packages/net/net.bbi bluebird/packages/net/bluebird.toml
	build/bluebird sdk generate bluebird/packages/net > $@.tmp && mv $@.tmp $@
OPENSSL_CFLAGS ?= $(shell pkg-config --cflags openssl)
OPENSSL_LIBS ?= $(shell pkg-config --libs openssl)
build/net.so: bluebird/packages/net/provider.c build/net_exports.h include/bluebird.h
	$(CC) -Iinclude -Ibuild $(OPENSSL_CFLAGS) $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@ $(OPENSSL_LIBS)

build/loopback-test-peer: tests/network/loopback_peer.c | build
	$(CC) $(CPPFLAGS) $(OPENSSL_CFLAGS) $(CFLAGS) $(LDFLAGS) $< -o $@ $(OPENSSL_LIBS)

.PHONY: net
build/http_clock_exports.h: build/bluebird bluebird/packages/http_clock/http_clock.bbi bluebird/packages/http_clock/bluebird.toml
	build/bluebird sdk generate bluebird/packages/http_clock > $@.tmp && mv $@.tmp $@

build/http_clock.so: bluebird/packages/http_clock/provider.c build/http_clock_exports.h include/bluebird.h
	$(CC) -Iinclude -Ibuild $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@

net: build/net.so build/http_clock.so
	install -d build/packages/http_clock
	install -m 644 bluebird/packages/http_clock/bluebird.toml bluebird/packages/http_clock/http_clock.bbi build/packages/http_clock/
	install -m 755 build/http_clock.so build/packages/http_clock/
	install -d build/packages/net
	install -m 644 bluebird/packages/net/bluebird.toml bluebird/packages/net/net.bbi build/packages/net/
	install -m 755 build/net.so build/packages/net/
	install -m 644 bluebird/packages/http.bb bluebird/packages/http_client.bb bluebird/packages/http_server.bb bluebird/packages/net_progress.bb bluebird/packages/http_options.bb build/packages/

.PHONY: testlib
testlib:
	install -d build/packages
	install -m 644 bluebird/packages/testlib.bb build/packages/

build/testenv_exports.h: build/bluebird bluebird/packages/testenv/testenv.bbi bluebird/packages/testenv/bluebird.toml
	build/bluebird sdk generate bluebird/packages/testenv > $@.tmp && mv $@.tmp $@
build/testenv.so: bluebird/packages/testenv/provider.c build/testenv_exports.h include/bluebird.h
	$(CC) -Iinclude -Ibuild $(CFLAGS) -fPIC -shared -Wl,-z,defs $< -o $@
.PHONY: testenv
testenv: build/testenv.so
	install -d build/packages/testenv
	install -m 644 bluebird/packages/testenv/bluebird.toml bluebird/packages/testenv/testenv.bbi build/packages/testenv/
	install -m 755 build/testenv.so build/packages/testenv/

SELFTEST_TIMEOUT_MS ?= 30000
export SELFTEST_FILTER ?=
.PHONY: test-selfhosted
test-selfhosted: all testlib testenv net build/packet.so build/box.so build/sample.so build/missing.so build/callbacks.so build/loopback-test-peer build/bbpkg-http-fixture build/linkage-test build/contracts.so
	@set -e; work=$$(mktemp -d build/selftest.XXXXXXXX); \
	trap 'rm -rf -- "$$work"' EXIT; \
	install -m 644 tests/selftest/*.bb build/packages/testlib.bb "$$work/"; \
	cp -R build/packages/testenv "$$work/"; \
	build/bluebird test "$$work" --timeout-ms $(SELFTEST_TIMEOUT_MS) --filter "$$SELFTEST_FILTER"

.PHONY: test-cross-compiler
export BB_SNAPSHOT_MODE ?=
export BB_SNAPSHOT_DIR ?=
test-cross-compiler: all testlib testenv
	@set -e; work=$$(mktemp -d build/cross-compiler.XXXXXXXX); \
	trap 'rm -rf -- "$$work"' EXIT; \
	install -m 644 tests/cross_compiler/compare.bb tests/selftest/runtime_trace.bb build/packages/testlib.bb "$$work/"; \
	cp -R build/packages/testenv "$$work/"; \
	build/bluebird "$$work/compare.bb"
