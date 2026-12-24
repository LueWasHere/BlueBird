#pragma once
#include "bytecode/image.h"
#include <bluebird.h>

bool open_provider(BBImage *, const char *path, const char *name, const char *version,
                   unsigned abi_minor, const BBSignature *contract, size_t count,
                   char *error, size_t capacity);
