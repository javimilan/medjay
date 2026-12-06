/* registro.c: la caja negra. El dron vuelve con el registro de la misión.
 *
 * Cada línea lleva el hash SHA-256 de la anterior más la suya, así que si
 * alguien borra o cambia una línea después, la cadena deja de cuadrar
 * (registro_verificar dice en qué línea). Formato, separado por tabuladores:
 *   número  tiempo  pieza  texto  hash */
#include "piezas.h"
#include "bus.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>

static void a_hex(const uint8_t *h, char *s) { for (int i = 0; i < 32; i++) sprintf(s + 2 * i, "%02x", h[i]); }

static void encadenar(uint8_t hash[32], const char *linea)
{
    uint8_t buf[32 + 300];
    size_t n = strlen(linea);
    if (n > 300) n = 300;
    memcpy(buf, hash, 32);
    memcpy(buf + 32, linea, n);
    sha256(buf, 32 + n, hash);
}

int registro_abrir(registro_t *r, const char *ruta)
{
    memset(r, 0, sizeof *r);
    r->f = fopen(ruta, "w");
    if (!r->f) return -1;
    fprintf(r->f, "# MedJay: caja negra de la misión. Cada línea lleva el SHA-256 encadenado.\n");
    fflush(r->f);
    return 0;
}

void registro_apuntar(registro_t *r, double t, const char *pieza, const char *texto)
{
    char linea[300];
    snprintf(linea, sizeof linea, "%u\t%.1f\t%s\t%s", r->n + 1, t, pieza, texto);
    encadenar(r->hash, linea);
    r->n++;
    if (r->f) {
        char h[65];
        a_hex(r->hash, h);
        fprintf(r->f, "%s\t%s\n", linea, h);
        fflush(r->f);
    }
}

void registro_cerrar(registro_t *r)
{
    if (r->f) fclose(r->f);
    r->f = NULL;
}

void registro_huella(const registro_t *r, char hex[65]) { a_hex(r->hash, hex); }

int registro_verificar(const char *ruta, unsigned *lineas)
{
    FILE *f = fopen(ruta, "r");
    if (!f) return -1;
    uint8_t hash[32] = { 0 };
    char l[512];
    unsigned n = 0;
    int mala = 0;
    while (fgets(l, sizeof l, f)) {
        if (l[0] == '#') continue;
        char *fin = strrchr(l, '\t');
        if (!fin) { mala = (int)n + 1; break; }
        *fin = 0;
        char *h = fin + 1;
        h[strcspn(h, "\r\n")] = 0;
        encadenar(hash, l);
        char calc[65];
        a_hex(hash, calc);
        n++;
        if (strcmp(calc, h) != 0) { mala = (int)n; break; }
    }
    fclose(f);
    if (lineas) *lineas = n;
    return mala;
}

static void al_evento(const mensaje_t *msg, void *ctx)
{
    registro_apuntar(ctx, msg->u.evento.t, msg->u.evento.pieza, msg->u.evento.texto);
}

void registro_conectar(registro_t *r) { bus_suscribir(MSG_EVENTO, al_evento, r); }
