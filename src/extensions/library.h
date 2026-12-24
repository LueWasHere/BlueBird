#pragma once
#include "bytecode/image.h"
#include <bluebird.h>

bool open_provider(BBImage *, const char *path, const char *name, const char *version,
                   const BBSignature *, size_t count, char *error, size_t capacity);
