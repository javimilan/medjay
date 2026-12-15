/* navegacion: compara GPS y cámara (src/navegacion.c) en su propio proceso. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"

int main(void)
{
    static navegacion_t n;
    comun_iniciar("navegacion");
    navegacion_iniciar(&n);
    if (bus_abrir("navegacion") != 0) return 1;
    navegacion_conectar(&n);
    registro("Ready: compares GPS with visual odometry; if they disagree, it stops trusting GPS");
    while (!bus_salida_pedida()) bus_esperar(0.1);
    bus_cerrar();
    return 0;
}
