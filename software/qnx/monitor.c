/* monitor: el monitor de muñeca del soldado (src/monitor.c), según el caso. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"
#include <stdio.h>

int main(void)
{
    comun_iniciar("monitor");
    if (!caso) { fprintf(stderr, "monitor: falta MEDJAY_CASO (lo pone medjay)\n"); return 2; }
    static monitor_t mon;
    monitor_iniciar(&mon, caso->escenario, 17, BASE_LAT + caso->km * 1000 / 111195.0, BASE_LON,
                    caso->clave_falsa ? CLAVE_FALSA : CLAVE_EQUIPO);
    if (bus_abrir("monitor") != 0) return 1;
    monitor_conectar(&mon);
    registro("Soldado 17 a %.0f km de la base%s", caso->km, caso->clave_falsa ? " (firma con una clave robada que no es la nuestra)" : "");

    double ult = -1e9;
    int vibraba = 0;
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        double t = reloj_sim();
        int antes = mon.avisos_enviados;
        monitor_paso(&mon, (float)t);
        const msg_constantes_t *c = &mon.ultimo;
        if (mon.vibrando && !vibraba) registro("Constantes graves: vibra 15 s por si es una falsa alarma");
        vibraba = mon.vibrando;
        if (mon.avisos_enviados > antes)
            registro("Nadie cancela (FC %.0f, PAS %.0f, SpO2 %.0f %%, IRC %.2f): una ráfaga de 20 bytes firmada",
                     c->fc, c->pas, c->spo2, c->irc);
        else if (t - ult >= 60) {
            ult = t;
            registro("FC %.0f · PAS %.0f · SpO2 %.0f %%%s · FR %.0f · %.1f °C · IRC %.2f%s",
                     c->fc, c->pas, c->spo2, c->spo2_fiable ? "" : " (no fiable)", c->fr, c->temp, c->irc,
                     c->torniquete_puesto ? " · con torniquete" : "");
        }
    }
    bus_cerrar();
    return 0;
}
