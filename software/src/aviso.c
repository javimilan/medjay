/* aviso.c: el aviso de 20 bytes que manda el monitor, cifrado y firmado.
 *
 * Cifrado: la posición, la gravedad y el motivo (bytes 6 a 15) van cifrados
 * con un flujo de clave que sale de HMAC-SHA256(clave de cifrado, soldado y
 * contador). El contador no se repite nunca, así que el flujo tampoco. Si el
 * enemigo graba la ráfaga, no sabe dónde está el herido. El id y el contador
 * van en claro porque hacen falta para comprobar las repeticiones.
 * Firma: HMAC sobre los 16 primeros bytes ya cifrados (primero se cifra y
 * luego se firma).
 *
 * Al recibir comprueba tres cosas: que lo firmó un monitor nuestro, que no es
 * una repetición de un aviso viejo grabado por el enemigo y que el mando no
 * ha revocado ese monitor (por ejemplo, si lo han capturado y lo usan de
 * cebo). Solo entonces lo descifra. */
#include "piezas.h"
#include "bus.h"
#include "evento.h"
#include "sha256.h"
#include <string.h>
#include <math.h>

static void pon16(uint8_t *b, uint16_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static void pon32(uint8_t *b, uint32_t v) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> (8 * i)); }
static uint16_t lee16(const uint8_t *b) { return (uint16_t)(b[0] | b[1] << 8); }
static uint32_t lee32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

void aviso_iniciar(aviso_t *a, const uint8_t clave[32])
{
    memset(a, 0, sizeof *a);
    memcpy(a->clave, clave, 32);
}

/* XOR de los bytes 6..15 con el flujo de clave de este soldado y contador */
static void cifrar(uint8_t t[AVISO_BYTES], const uint8_t clave[32])
{
    uint8_t kc[32], flujo[32];
    hmac_sha256(clave, 32, (const uint8_t *)"cifrado del aviso", 17, kc);   /* clave distinta de la de firmar */
    hmac_sha256(kc, 32, t, 6, flujo);                                         /* soldado y contador: nonce */
    for (int i = 0; i < 10; i++) t[6 + i] ^= flujo[i];
}

void aviso_construir(uint8_t t[AVISO_BYTES], const uint8_t clave[32], uint16_t soldado,
                     uint32_t contador, double lat, double lon, uint8_t gravedad, uint8_t motivo)
{
    pon16(t, soldado);
    pon32(t + 2, contador);
    pon32(t + 6, (uint32_t)(int32_t)lround(lat * 1e7));
    pon32(t + 10, (uint32_t)(int32_t)lround(lon * 1e7));
    t[14] = gravedad;
    t[15] = motivo;
    cifrar(t, clave);
    uint8_t mac[32];
    hmac_sha256(clave, 32, t, 16, mac);
    memcpy(t + 16, mac, 4);
}

int aviso_verificar(aviso_t *a, const uint8_t t[AVISO_BYTES], msg_aviso_valido_t *s)
{
    uint8_t mac[32];
    hmac_sha256(a->clave, 32, t, 16, mac);
    /* comparación en tiempo constante */
    uint8_t dif = 0;
    for (int i = 0; i < 4; i++) dif |= (uint8_t)(mac[i] ^ t[16 + i]);
    if (dif) { a->rechazados_firma++; return -1; }

    uint16_t id = lee16(t);
    uint32_t cont = lee32(t + 2);
    for (int r = 0; r < a->nrevocados; r++)
        if (a->revocados[r] == id) { a->rechazados_revocado++; return -3; }
    int i;
    for (i = 0; i < a->nvisto; i++) if (a->visto[i].id == id) break;
    if (i < a->nvisto) {
        if (cont <= a->visto[i].contador) { a->rechazados_repeticion++; return -2; }
        a->visto[i].contador = cont;
    } else if (a->nvisto < AVISO_SOLDADOS_MAX) {
        a->visto[a->nvisto].id = id; a->visto[a->nvisto].contador = cont; a->nvisto++;
    }
    uint8_t claro[AVISO_BYTES];
    memcpy(claro, t, AVISO_BYTES);
    cifrar(claro, a->clave);                                  /* XOR otra vez: descifra */
    s->soldado = id;
    s->contador = cont;
    s->lat = (int32_t)lee32(claro + 6) / 1e7;
    s->lon = (int32_t)lee32(claro + 10) / 1e7;
    s->gravedad = claro[14];
    s->motivo = claro[15];
    a->aceptados++;
    return 0;
}

void aviso_revocar(aviso_t *a, uint16_t soldado)
{
    for (int r = 0; r < a->nrevocados; r++) if (a->revocados[r] == soldado) return;
    if (a->nrevocados < AVISO_SOLDADOS_MAX) a->revocados[a->nrevocados++] = soldado;
}

static void al_recibir(const mensaje_t *m, void *ctx)
{
    aviso_t *a = ctx;
    mensaje_t r = { .tipo = MSG_AVISO_VALIDO };
    if (aviso_verificar(a, m->u.aviso.trama, &r.u.aviso_valido) == 0) bus_publicar(&r);
}

static void al_revocar(const mensaje_t *m, void *ctx)
{
    aviso_revocar(ctx, m->u.revocar.soldado);
    evento(0, "aviso", "El mando revoca el monitor del soldado %u: sus avisos ya no valen", m->u.revocar.soldado);
}

void aviso_conectar(aviso_t *a)
{
    bus_suscribir(MSG_AVISO, al_recibir, a);
    bus_suscribir(MSG_REVOCAR, al_revocar, a);
}
