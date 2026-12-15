/* escena: los de fuera y el mundo (src/escena.c), según el caso.
 * En QNX, las incidencias del torniquete van al proceso manguito y «matar»
 * es un SIGKILL de verdad al proceso, que HAM tiene que levantar. Los tiempos
 * del torniquete son reales (15, 30 y 45 s después de ponerlo). */
#include "bus.h"
#include "comun.h"
#include "escena.h"
#include "piezas.h"
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static int coid_mg = -1;

static void op_fuga(void *ctx, double f)
{
    (void)ctx;
    manguito_pide_t p;
    memset(&p, 0, sizeof p);
    p.fuga = (float)f;
    manguito_hablar(&coid_mg, MG_INCIDENCIA, &p, NULL);
}

static void op_resbala(void *ctx, double caida, double aop)
{
    (void)ctx;
    manguito_pide_t p;
    memset(&p, 0, sizeof p);
    p.fuga = -1; p.caida = (float)caida; p.nueva_aop = (float)aop;
    manguito_hablar(&coid_mg, MG_INCIDENCIA, &p, NULL);
}

static void op_matar(void *ctx, const char *proceso)
{
    (void)ctx;
    pid_t pid = pid_de(proceso);
    if (pid > 0 && kill(pid, SIGKILL) == 0) registro("SIGKILL to process «%s» (pid %d)", nombre_visible(proceso), (int)pid);
    else registro("Process «%s» not found, cannot kill it", nombre_visible(proceso));
}

int main(void)
{
    comun_iniciar("escena");
    if (!caso) { fprintf(stderr, "escena: MEDJAY_CASO is missing (medjay sets it)\n"); return 2; }
    static escena_t e;
    escena_ops_t ops = { op_fuga, op_resbala, op_matar, NULL, NULL, { 15, 30, 45 } };
    escena_iniciar(&e, caso, ops, BASE_LAT, BASE_LON);
    e.manual = getenv("MEDJAY_MANUAL") != NULL;
    if (e.manual) registro("Manual mode: command and the medic decide from the ground station");
    if (bus_abrir("escena") != 0) return 1;
    escena_conectar(&e);
    const double dura_tq = caso->incidencias_tq ? 70 : 20;
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        double t = reloj_sim(), tr = reloj_mono();
        escena_paso(&e, t, tr);
        if (escena_terminada(&e, t, tr, dura_tq)) break;
    }
    bus_cerrar();
    return 0;
}
