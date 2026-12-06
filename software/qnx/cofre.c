/* cofre: cabrestante y registro de la carga (src/cofre.c) en su propio proceso. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"

int main(void)
{
    static cofre_t c;
    comun_iniciar("cofre");
    cofre_iniciar(&c);
    if (bus_abrir("cofre") != 0) return 1;
    cofre_conectar(&c);
    registro("Listo: cofre MARCH de 2,3 kg en el cabrestante; plasma a %.0f °C", c.temp);
    double t_prev = reloj_sim();
    while (!bus_salida_pedida()) {
        bus_esperar(0.02);
        double t = reloj_sim();
        if (t > t_prev) cofre_paso(&c, t, t - t_prev);
        t_prev = t;
    }
    bus_cerrar();
    return 0;
}
