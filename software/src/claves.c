/* claves.c: claves de prueba y firmas cortas (ver claves.h). */
#include "claves.h"
#include "sha256.h"
#include <string.h>

const uint8_t CLAVE_EQUIPO[32] = "clave-de-prueba-del-equipo-0001";
const uint8_t CLAVE_FALSA[32]  = "clave-que-no-es-nuestra-9999999";
const uint8_t CLAVE_MEDICO[32] = "clave-del-medico-de-la-base-001";

void firma8(const uint8_t clave[32], const char *etiqueta, uint32_t numero, uint16_t id, uint8_t mac[8])
{
    uint8_t m[48], h[32];
    size_t n = strlen(etiqueta);
    if (n > 40) n = 40;
    memcpy(m, etiqueta, n);
    for (int i = 0; i < 4; i++) m[n + i] = (uint8_t)(numero >> (8 * i));
    m[n + 4] = (uint8_t)id; m[n + 5] = (uint8_t)(id >> 8);
    hmac_sha256(clave, 32, m, n + 6, h);
    memcpy(mac, h, 8);
}

int firma8_ok(const uint8_t clave[32], const char *etiqueta, uint32_t numero, uint16_t id, const uint8_t mac[8])
{
    uint8_t bien[8], dif = 0;
    firma8(clave, etiqueta, numero, id, bien);
    for (int i = 0; i < 8; i++) dif |= (uint8_t)(bien[i] ^ mac[i]);     /* tiempo constante */
    return dif == 0;
}
