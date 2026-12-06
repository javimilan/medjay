/* sha256.h: SHA-256 y HMAC-SHA256 sin dependencias (para firmar los avisos). */
#ifndef SHA256_H
#define SHA256_H

#include <stddef.h>
#include <stdint.h>

void sha256(const uint8_t *datos, size_t n, uint8_t salida[32]);
void hmac_sha256(const uint8_t *clave, size_t nclave, const uint8_t *datos, size_t n, uint8_t salida[32]);

#endif
