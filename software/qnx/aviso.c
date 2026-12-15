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
    registro("Ready: only alerts signed with the team key and a new counter get through");

    int ok = 0, firma = 0, rep = 0;
    while (!bus_salida_pedida()) {
        bus_esperar(0.1);
        if (a.aceptados > ok) registro("Valid alert: the signature matches and the counter is new. Passed to the mission");
        if (a.rechazados_firma > firma) registro("Alert REJECTED: the signature is not from one of our monitors");
        if (a.rechazados_repeticion > rep) registro("Alert REJECTED: it replays an old one (counter already seen)");
        ok = a.aceptados; firma = a.rechazados_firma; rep = a.rechazados_repeticion;
    }
    bus_cerrar();
    return 0;
}
