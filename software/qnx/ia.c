/* ia: la IA que propone el kit (src/ia.c) en su propio proceso. Es la que se
 * mata en el vídeo: HAM la levanta y el vuelo ni se entera. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"

int main(void)
{
    static ia_t a;
    comun_iniciar("ia");
    ia_iniciar(&a);
    if (bus_abrir("ia") != 0) return 1;
    ia_conectar(&a);
    if (arranques_de("ia") > 1) registro("Restarted by HAM (start %u): asks again for whatever it is missing", arranques_de("ia"));
    else registro("Ready: asks where the wound is and adapts the MARCH kit; a person always confirms");
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        ia_paso(&a, reloj_sim());
    }
    bus_cerrar();
    return 0;
}
