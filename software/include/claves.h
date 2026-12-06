/* claves.h: claves de PRUEBA del prototipo (las mismas en el PC y en QNX).
 * En el producto irían en un elemento seguro y se renovarían; aquí son
 * fijas para que las pruebas den siempre lo mismo. */
#ifndef CLAVES_H
#define CLAVES_H

#include <stdint.h>

extern const uint8_t CLAVE_EQUIPO[32];   /* firma los avisos y la baliza UWB     */
extern const uint8_t CLAVE_FALSA[32];    /* la de un monitor que no es nuestro   */
extern const uint8_t CLAVE_MEDICO[32];   /* autoriza aflojar el torniquete       */

/* HMAC-SHA256 recortado a 8 bytes de una etiqueta, un número y un id */
void firma8(const uint8_t clave[32], const char *etiqueta, uint32_t numero, uint16_t id, uint8_t mac[8]);
int  firma8_ok(const uint8_t clave[32], const char *etiqueta, uint32_t numero, uint16_t id, const uint8_t mac[8]);

#endif
