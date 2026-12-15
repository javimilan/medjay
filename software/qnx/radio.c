/* radio: el enlace con el puesto de mando (src/enlace.c) en su propio proceso.
 * Si lo matan, HAM lo levanta y el dron no deja de volar: la misión sigue con
 * lo que tiene cargado. Lo que estaba en cola se pierde y el mando lo repite. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"

int main(void)
{
    static enlace_t e;
    comun_iniciar("radio");
    enlace_iniciar(&e);
    if (bus_abrir("radio") != 0) return 1;
    enlace_conectar(&e);
    if (arranques_de("radio") > 1) registro("Restarted by HAM (start %u): the link is back", arranques_de("radio"));
    else registro("Ready: mesh and Starlink to command; the 20-byte LoRa alert is %.1f ms on air", e.lora_ms);
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        enlace_paso(&e, reloj_sim());
    }
    bus_cerrar();
    return 0;
}
