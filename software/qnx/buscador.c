/* buscador: cámara térmica y baliza UWB (src/buscador.c) en su propio proceso. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"

int main(void)
{
    static buscador_t b;
    comun_iniciar("buscador");
    buscador_iniciar(&b, CLAVE_EQUIPO);
    if (bus_abrir("buscador") != 0) return 1;
    buscador_conectar(&b);
    registro("Listo: térmica a 8,5 Hz solo en los últimos metros; baliza UWB con reto de un solo uso");
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        buscador_paso(&b, reloj_sim());
    }
    bus_cerrar();
    return 0;
}
