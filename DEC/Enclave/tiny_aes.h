#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Minimal tiny-AES-c like interface for AES-256-CBC decrypt inside SGX

struct AES_ctx {
    uint8_t RoundKey[240]; // AES-256: 14 rounds -> 240 bytes
    uint8_t Iv[16];
};

void AES_init_ctx_iv(struct AES_ctx* ctx, const uint8_t* key, const uint8_t* iv);
void AES_CBC_decrypt_buffer(struct AES_ctx* ctx, uint8_t* buf, size_t length);

#ifdef __cplusplus
}
#endif



