/* intruso: hace de IA comprometida para probar la política de seguridad.
 *
 *   intruso        (con una misión en marcha: medjay ... & y luego intruso)
 *
 * Pasa al tipo de la IA (ia_t) igual que el proceso ia, y prueba a abrir
 * conexiones: a la misión (la IA le habla de verdad) y a lo que mueve el dron o
 * aprieta el torniquete (no debería poder). No manda ningún mensaje: solo abre
 * y cierra. Con la imagen segura, QNX rechaza las conexiones que la política no
 * permite; sin política, todas se abren. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <secpol/secpol.h>
#include <sys/dispatch.h>

typedef struct {
    const char *destino;
    int es_ruta;           /* 1: open() de un dispositivo; 0: name_open() */
    int debe;              /* 1: la IA lo necesita; 0: no debería poder    */
} prueba_t;

static const prueba_t PRUEBAS[] = {
    { "medjay_mision",     0, 1 },
    { "medjay_registro",   0, 1 },
    { "medjay_vuelo",      0, 0 },
    { "/dev/pixhawk",      1, 0 },
    { "medjay_torniquete", 0, 0 },
    { "medjay_manguito",   0, 0 },
    { "medjay_radio",      0, 0 },
};

int main(void)
{
    int con_politica = secpol_transition_type(NULL, "ia", 0) == 0;
    printf("intruso: %s\n", con_politica ? "ahora soy ia_t, el tipo de la IA"
                                         : "sin política de seguridad: sigo con el tipo del terminal");
    int mal = 0;
    for (size_t i = 0; i < sizeof PRUEBAS / sizeof PRUEBAS[0]; i++) {
        const prueba_t *p = &PRUEBAS[i];
        int fd = p->es_ruta ? open(p->destino, O_RDWR) : name_open(p->destino, 0);
        int e = errno;
        if (fd != -1) { if (p->es_ruta) close(fd); else name_close(fd); }
        int abierta = fd != -1;
        const char *nota = abierta == p->debe ? "bien" : "MAL";
        if (abierta != p->debe) mal++;
        printf("  %-18s %-10s %-24s %s\n", p->destino, p->debe ? "la usa" : "no la usa",
               abierta ? "abierta" : strerror(e), nota);
    }
    printf("intruso: %s\n", mal ? "la IA llega a sitios que no necesita" : "la IA solo llega a lo que necesita");
    return mal ? 1 : 0;
}
