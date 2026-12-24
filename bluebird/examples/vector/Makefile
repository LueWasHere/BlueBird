BLUEBIRD ?= bluebird
.PHONY: all
all:
	@set -eu; \
	target=$$("$(BLUEBIRD)" sdk --target); \
	include=$$("$(BLUEBIRD)" sdk --include-dir); \
	cflags=$$("$(BLUEBIRD)" sdk --cflags); \
	ldflags=$$("$(BLUEBIRD)" sdk --ldflags); \
	dir="vector/native/$$target"; mkdir -p "$$dir"; \
	"$(BLUEBIRD)" sdk generate vector > "$$dir/exports.h"; \
	$(CC) $(CPPFLAGS) $(CFLAGS) $$cflags -I"$$include" -I"$$dir" vector/provider.c \
	    $(LDFLAGS) $$ldflags -o "$$dir/vector.so"
