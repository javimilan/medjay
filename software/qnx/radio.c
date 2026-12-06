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
    if (arranques_de("radio") > 1) registro("Reiniciada por HAM (arranque %u): vuelve el enlace", arranques_de("radio"));
    else registro("Lista: malla y Starlink con el mando; el aviso LoRa de 20 bytes está %.1f ms en el aire", e.lora_ms);
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        enlace_paso(&e, reloj_sim());
    }
    bus_cerrar();
    return 0;
}
