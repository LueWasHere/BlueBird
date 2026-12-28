#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint64_t total;
    uint8_t block[64];
    size_t used;
} BbSha256;

void bb_sha256_init(BbSha256 *ctx);
void bb_sha256_update(BbSha256 *ctx, const void *data, size_t len);
void bb_sha256_final(BbSha256 *ctx, uint8_t digest[32]);
void bb_sha256_hex(const uint8_t digest[32], char out[65]);
void bb_sha256_bytes_hex(const void *data, size_t len, char out[65]);
bool bb_sha256_valid_hex(const char *s);
uint32_t bb_crc32(const void *data, size_t len);
