/* aviso: comprueba la firma y el contador de cada aviso de 20 bytes que llega
 * por radio (aviso.c, la misma pieza que en el PC) y pasa a la misión solo
 * los buenos. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"

int main(void)
{
    static aviso_t a;
    comun_iniciar("aviso");
    aviso_iniciar(&a, CLAVE_EQUIPO);
    if (bus_abrir("aviso") != 0) return 1;
    aviso_conectar(&a);
    registro("Listo: solo pasan avisos firmados con la clave del equipo y con contador nuevo");

    int ok = 0, firma = 0, rep = 0;
    while (!bus_salida_pedida()) {
        bus_esperar(0.1);
        if (a.aceptados > ok) registro("Aviso válido: la firma cuadra y el contador es nuevo. Pasa a la misión");
        if (a.rechazados_firma > firma) registro("Aviso RECHAZADO: la firma no es de un monitor nuestro");
        if (a.rechazados_repeticion > rep) registro("Aviso RECHAZADO: es la repetición de uno viejo (contador ya visto)");
        ok = a.aceptados; firma = a.rechazados_firma; rep = a.rechazados_repeticion;
    }
    bus_cerrar();
    return 0;
}
