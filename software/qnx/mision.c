/* mision: la máquina de estados de la misión (mision.c, la misma del PC).
 *
 *   mision [-v viento_m_s]
 *
 * Avanza con el reloj de la misión (acelerado por el lanzador), escribe cada
 * evento y publica su estado cada medio segundo y en cada cambio de fase. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    double viento = 0;
    int op;
    while ((op = getopt(argc, argv, "v:")) != -1) {
        if (op == 'v') viento = atof(optarg);
        else { fprintf(stderr, "usage: mision [-v wind_m_s]\n"); return 2; }
    }
    static mision_t m;
    comun_iniciar("mision");
    if (caso && viento == 0) viento = caso->viento;
    mision_iniciar(&m, BASE_LAT, BASE_LON, viento);
    if (bus_abrir("mision") != 0) return 1;
    mision_conectar(&m);
    registro("Ready at the base (%.4f, %.4f), wind %.0f m/s. Waiting for alerts", BASE_LAT, BASE_LON, viento);

    double t_prev = reloj_sim(), ult_estado = -1;
    int fase_publicada = -1, impresos = 0;
    while (!bus_salida_pedida()) {
        bus_esperar(0.02);
        double t = reloj_sim(), dt = t - t_prev;
        t_prev = t;
        if (dt > 0) mision_paso(&m, t, dt);

        for (; impresos < m.nev; impresos++) registro_en(m.ev[impresos].t, "%s", m.ev[impresos].txt);

        if ((int)m.fase != fase_publicada || reloj_mono() - ult_estado >= 0.5) {
            mensaje_t e = { .tipo = MSG_ESTADO_MISION };
            e.u.estado.fase = m.fase;
            e.u.estado.t = (float)t;
            e.u.estado.x_km = (float)(mision_distancia_base(&m) / 1000);
            e.u.estado.alt_m = m.tel.alt_m;
            e.u.estado.energia_wh = m.tel.energia_wh;
            e.u.estado.potencia_w = m.tel.potencia_w;
            bus_publicar(&e);
            fase_publicada = m.fase;
            ult_estado = reloj_mono();
        }
    }
    if (m.fase == F_FIN)
        registro("Landed with %.0f Wh (%.0f %% of the usable battery)", m.energia_aterrizaje_wh,
                 100 * m.energia_aterrizaje_wh / m.perfil.energia_util_wh);
    bus_cerrar();
    return 0;
}
