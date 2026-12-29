#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool bb_http_fetch(const char *url, const char *ca_bundle, int timeout_ms,
                   uint8_t **out_data, size_t *out_size,
                   char *err, size_t err_cap);
