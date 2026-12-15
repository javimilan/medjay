/* monitor: el monitor de muñeca del soldado (src/monitor.c), según el caso. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"
#include <stdio.h>

int main(void)
{
    comun_iniciar("monitor");
    if (!caso) { fprintf(stderr, "monitor: MEDJAY_CASO is missing (medjay sets it)\n"); return 2; }
    static monitor_t mon;
    monitor_iniciar(&mon, caso->escenario, 17, BASE_LAT + caso->km * 1000 / 111195.0, BASE_LON,
                    caso->clave_falsa ? CLAVE_FALSA : CLAVE_EQUIPO);
    if (bus_abrir("monitor") != 0) return 1;
    monitor_conectar(&mon);
    registro("Soldier 17 at %.0f km from the base%s", caso->km, caso->clave_falsa ? " (signs with a stolen key that is not ours)" : "");

    double ult = -1e9;
    int vibraba = 0;
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        double t = reloj_sim();
        int antes = mon.avisos_enviados;
        monitor_paso(&mon, (float)t);
        const msg_constantes_t *c = &mon.ultimo;
        if (mon.vibrando && !vibraba) registro("Serious vital signs: vibrates 15 s in case it is a false alarm");
        vibraba = mon.vibrando;
        if (mon.avisos_enviados > antes)
            registro("Nobody cancels (HR %.0f, SBP %.0f, SpO2 %.0f %%, CRI %.2f): one signed 20-byte burst",
                     c->fc, c->pas, c->spo2, c->irc);
        else if (t - ult >= 60) {
            ult = t;
            registro("HR %.0f · SBP %.0f · SpO2 %.0f %%%s · RR %.0f · %.1f °C · CRI %.2f%s",
                     c->fc, c->pas, c->spo2, c->spo2_fiable ? "" : " (unreliable)", c->fr, c->temp, c->irc,
                     c->torniquete_puesto ? " · tourniquet on" : "");
        }
    }
    bus_cerrar();
    return 0;
}
