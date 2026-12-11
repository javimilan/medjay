/* torniquete: el lazo de control del manguito a 50 Hz, en tiempo real.
 *
 *   torniquete [-n] [-p prioridad]
 *     -n  sin tiempo real: el lazo corre con la prioridad normal (para la
 *         comparación del vídeo, con el proceso carga en marcha)
 *     -p  prioridad del lazo (50 por defecto)
 *
 * Hilos:
 *   lazo       SCHED_SPORADIC a prioridad 50: tiene garantizados 5 ms de CPU
 *              cada 20 ms aunque haya carga, y si se desmadra baja a la
 *              prioridad 8 y no bloquea al resto. Cada 20 ms lee el sensor,
 *              calcula (torniquete_control, la misma ley que en el PC) y
 *              escribe bomba y válvula. Mide cuánto tarda en despertar.
 *   principal  prioridad normal: publica la presión y el informe de retrasos.
 *              Así el lazo nunca espera a otros procesos más lentos.
 *   receptor   el del bus: recibe las órdenes de inflar y desinflar.
 *
 * Lo vigila HAM: si cae, lo reinicia, y este lee de la memoria compartida si
 * estaba apretando y a cuánto, y sigue sin soltar. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PERIODO_NS     20000000L   /* 50 Hz */
#define PRESUPUESTO_NS  5000000L   /* 5 ms de CPU garantizados por periodo */
#define PRIO_BAJA       8

static torniquete_t k;              /* solo lo toca el hilo del lazo */
static estado_tq_t *est;
static int coid_mg = -1;
static int sin_rt, prio = 50;

/* lo que el lazo deja al hilo principal */
#define N_TRAMOS 5
static const double TRAMO_US[N_TRAMOS] = { 50, 200, 1000, 5000, 1e30 };
static pthread_mutex_t cerrojo = PTHREAD_MUTEX_INITIALIZER;
typedef struct {
    double medida, objetivo;
    uint8_t alarma, activo, sin_manguito;
    long ciclos, perdidos;                         /* totales */
    long n; double suma_us, max_us, trabajo_max_us; /* desde el último informe */
    long nv; double suma_v, max_v;                 /* desde el último mensaje a la estación */
    double max_total_us;
    long tramo[N_TRAMOS];
} compartido_t;
static compartido_t comp;

static void sumar_ns(struct timespec *t, long ns)
{
    t->tv_nsec += ns;
    while (t->tv_nsec >= 1000000000L) { t->tv_nsec -= 1000000000L; t->tv_sec++; }
}

static double dif_us(const struct timespec *a, const struct timespec *b)   /* a - b */
{
    return ((double)(a->tv_sec - b->tv_sec) * 1e9 + (double)(a->tv_nsec - b->tv_nsec)) / 1e3;
}

static void *lazo(void *arg)
{
    (void)arg;
    struct timespec sig, ya, fin;
    clock_gettime(CLOCK_MONOTONIC, &sig);
    double t_prev = reloj_real();
    while (!bus_salida_pedida()) {
        sumar_ns(&sig, PERIODO_NS);
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &sig, NULL) == EINTR) {}
        clock_gettime(CLOCK_MONOTONIC, &ya);
        double retraso = dif_us(&ya, &sig);
        int perdido = retraso > PERIODO_NS / 1e3;
        if (perdido) sig = ya;                      /* no recupera ciclos: sigue desde ahora */

        bus_repartir();                             /* órdenes de inflar o desinflar */
        double t = reloj_real(), dt = t - t_prev;
        t_prev = t;

        manguito_pide_t p;
        manguito_responde_t r;
        memset(&p, 0, sizeof p);
        int ok = manguito_hablar(&coid_mg, MG_LEER, &p, &r) == 0;
        if (ok) {
            torniquete_control(&k, t, dt, r.medida);
            if (k.activo && k.t_alcanza < 0 && r.medida >= k.objetivo - 5) k.t_alcanza = t - k.t_inicio;
            p.activo = (uint8_t)k.activo;
            p.u_bomba = (float)k.u_bomba;
            p.u_valvula = (float)k.u_valvula;
            p.objetivo = (float)k.objetivo;
            ok = manguito_hablar(&coid_mg, MG_ESCRIBIR, &p, &r) == 0;
        }
        /* lo que tiene que sobrevivir a un reinicio */
        est->activo = (uint8_t)k.activo;
        est->objetivo = (float)k.objetivo;
        est->t_inicio = k.t_inicio;
        est->t_alcanza = k.t_alcanza;

        clock_gettime(CLOCK_MONOTONIC, &fin);
        double trabajo = dif_us(&fin, &ya);
        pthread_mutex_lock(&cerrojo);
        comp.medida = k.medida; comp.objetivo = k.objetivo; comp.alarma = k.alarma;
        comp.activo = (uint8_t)k.activo; comp.sin_manguito = (uint8_t)!ok;
        comp.ciclos++; comp.perdidos += perdido;
        comp.n++; comp.suma_us += retraso;
        if (retraso > comp.max_us) comp.max_us = retraso;
        comp.nv++; comp.suma_v += retraso;
        if (retraso > comp.max_v) comp.max_v = retraso;
        if (retraso > comp.max_total_us) comp.max_total_us = retraso;
        if (trabajo > comp.trabajo_max_us) comp.trabajo_max_us = trabajo;
        for (int i = 0; i < N_TRAMOS; i++) if (retraso < TRAMO_US[i]) { comp.tramo[i]++; break; }
        pthread_mutex_unlock(&cerrojo);
    }
    return NULL;
}

static int crear_lazo(pthread_t *h)
{
    pthread_attr_t at;
    pthread_attr_init(&at);
    if (!sin_rt) {
        struct sched_param sp;
        memset(&sp, 0, sizeof sp);
        sp.sched_priority = prio;
        sp.sched_ss_low_priority = PRIO_BAJA;
        sp.sched_ss_max_repl = 5;
        sp.sched_ss_repl_period.tv_sec = 0;
        sp.sched_ss_repl_period.tv_nsec = PERIODO_NS;
        sp.sched_ss_init_budget.tv_sec = 0;
        sp.sched_ss_init_budget.tv_nsec = PRESUPUESTO_NS;
        pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&at, SCHED_SPORADIC);
        pthread_attr_setschedparam(&at, &sp);
    }
    int e = pthread_create(h, &at, lazo, NULL);
    pthread_attr_destroy(&at);
    return e;
}

int main(int argc, char **argv)
{
    int op;
    while ((op = getopt(argc, argv, "np:")) != -1) {
        if (op == 'n') sin_rt = 1;
        else if (op == 'p') prio = atoi(optarg);
        else { fprintf(stderr, "uso: torniquete [-n] [-p prioridad]\n"); return 2; }
    }
    comun_iniciar("torniquete");
    est = estado_tq_abrir(1);
    if (!est) { perror("torniquete: memoria compartida"); return 1; }

    torniquete_iniciar(&k, 195.0);
    k.clave_medico = CLAVE_MEDICO;
    if (est->magia == ESTADO_TQ_MAGIA) {
        reloj_fijar(est->t0_mono, est->velocidad);  /* HAM no pasa el entorno del lanzador */
        if (est->activo) {
            k.activo = 1;
            k.objetivo = est->objetivo;
            k.t_inicio = est->t_inicio;
            k.t_alcanza = est->t_alcanza;
        }
    } else {
        memset(est, 0, sizeof *est);
        est->t0_mono = reloj_t0();
        est->velocidad = reloj_velocidad();
        est->t_alcanza = -1;
        est->magia = ESTADO_TQ_MAGIA;
    }
    est->arranques++;
    est->pid = getpid();
    if (est->arranques > 1)
        registro("Reiniciado (arranque %u, pid %d)%s", est->arranques, (int)getpid(),
                 k.activo ? "; estaba apretando y sigue sin soltar" : "");

    if (bus_abrir("torniquete") != 0) return 1;
    torniquete_conectar(&k);

    pthread_t h;
    int e = crear_lazo(&h);
    if (e != 0 && !sin_rt) {
        fprintf(stderr, "torniquete: no puedo crear el lazo con SCHED_SPORADIC (%s); sigo sin tiempo real\n", strerror(e));
        sin_rt = 1;
        e = crear_lazo(&h);
    }
    if (e != 0) { fprintf(stderr, "torniquete: no puedo crear el lazo (%s)\n", strerror(e)); return 1; }
    if (est->arranques == 1)
        registro("Lazo a 50 Hz %s", sin_rt ? "SIN tiempo real (prioridad normal)"
                                           : "con SCHED_SPORADIC: prioridad 50, 5 ms garantizados cada 20 ms");

    double ult_informe = reloj_mono();
    while (!bus_salida_pedida()) {
        dormir(0.5);
        pthread_mutex_lock(&cerrojo);
        compartido_t c = comp;
        int informe = reloj_mono() - ult_informe >= 5.0;
        if (informe) { comp.n = 0; comp.suma_us = comp.max_us = comp.trabajo_max_us = 0; }
        comp.nv = 0; comp.suma_v = comp.max_v = 0;     /* cada mensaje lleva su propia ventana */
        pthread_mutex_unlock(&cerrojo);

        if (c.activo) {
            mensaje_t m = { .tipo = MSG_PRESION };
            m.u.presion.t = (float)reloj_sim();
            m.u.presion.presion = (float)c.medida;
            m.u.presion.objetivo = (float)c.objetivo;
            m.u.presion.alarma = c.alarma;
            m.u.presion.rt_activo = (uint8_t)!sin_rt;
            m.u.presion.rt_media_us = (float)(c.nv ? c.suma_v / c.nv : 0);
            m.u.presion.rt_max_us = (float)c.max_v;
            m.u.presion.rt_ciclos = (uint32_t)c.ciclos;
            m.u.presion.rt_perdidos = (uint32_t)c.perdidos;
            bus_publicar(&m);
        }
        if (informe) {
            ult_informe = reloj_mono();
            if (c.activo || c.sin_manguito)
                registro("Lazo 50 Hz · despierta con %.0f µs de retraso de media y %.0f de máximo · trabajo máx. %.0f µs · %ld ciclos perdidos de %ld%s",
                         c.n ? c.suma_us / c.n : 0, c.max_us, c.trabajo_max_us, c.perdidos, c.ciclos,
                         c.sin_manguito ? " · SIN MANGUITO" : "");
        }
    }
    pthread_join(h, NULL);
    registro("Fin. Retraso al despertar en %ld ciclos: <50 µs %ld · <200 µs %ld · <1 ms %ld · <5 ms %ld · más %ld. Máximo %.0f µs; perdidos %ld",
             comp.ciclos, comp.tramo[0], comp.tramo[1], comp.tramo[2], comp.tramo[3], comp.tramo[4], comp.max_total_us, comp.perdidos);
    bus_cerrar();
    return 0;
}
