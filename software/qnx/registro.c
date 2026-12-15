/* registro: la caja negra (src/registro.c) en su propio proceso.
 *
 *   registro              escribe /dev/shmem/medjay_caja_negra.log y enseña
 *                         por la consola los eventos de las demás piezas
 *   registro -v [ruta]    comprueba la cadena de hashes de una caja negra */
#include "bus.h"
#include "comun.h"
#include "piezas.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define RUTA "/dev/shmem/medjay_caja_negra.log"

static registro_t caja;

/* además de guardarlo, lo enseña (la misión ya escribe lo suyo) */
static void al_evento(const mensaje_t *m, void *ctx)
{
    (void)ctx;
    if (strcmp(m->u.evento.pieza, "mision") != 0) {
        char quien[16];
        snprintf(quien, sizeof quien, "%s", m->u.evento.pieza);
        printf("[%-10s %7.1f s] %s\n", nombre_visible(quien), m->u.evento.t, m->u.evento.texto);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-v")) {
        const char *ruta = argc > 2 ? argv[2] : RUTA;
        unsigned n;
        int r = registro_verificar(ruta, &n);
        if (r < 0) { printf("Cannot open %s\n", ruta); return 2; }
        if (r == 0) printf("%s: %u lines, the hash chain checks out\n", ruta, n);
        else printf("%s: line %d does not match! Someone changed or deleted something\n", ruta, r);
        return r ? 1 : 0;
    }
    comun_iniciar("registro");
    if (registro_abrir(&caja, RUTA) != 0) { perror("registro: " RUTA); return 1; }
    if (bus_abrir("registro") != 0) return 1;
    registro_conectar(&caja);
    bus_suscribir(MSG_EVENTO, al_evento, NULL);
    registro("Black box at " RUTA " (chained SHA-256)");
    while (!bus_salida_pedida()) bus_esperar(0.1);
    char h[65];
    registro_huella(&caja, h);
    registro("Done: %u events; final hash %.16s… («registro -v» checks it)", caja.n, h);
    registro_cerrar(&caja);
    bus_cerrar();
    return 0;
}
