/* carga: satura la CPU para comprobar que el torniquete aguanta.
 *
 *   carga [-p prioridad] [-s segundos] [-n hilos]
 *
 * Lanza un hilo SCHED_FIFO por CPU (o -n) que gira sin parar durante -s
 * segundos (20) a prioridad -p (20, por encima de lo normal, que es 10, y por
 * debajo del lazo del torniquete, que es 50). Mientras dura, los procesos de
 * prioridad normal casi no corren; el torniquete con SCHED_SPORADIC sí. Con
 * `torniquete -n` (sin tiempo real) se ve la diferencia. */
#include "comun.h"
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static double fin;

static void *quemar(void *arg)
{
    (void)arg;
    volatile unsigned long x = 0;
    while (reloj_mono() < fin) x++;
    return NULL;
}

int main(int argc, char **argv)
{
    int prio = 20, n = (int)sysconf(_SC_NPROCESSORS_ONLN), op;
    double seg = 20;
    while ((op = getopt(argc, argv, "p:s:n:")) != -1) {
        if (op == 'p') prio = atoi(optarg);
        else if (op == 's') seg = atof(optarg);
        else if (op == 'n') n = atoi(optarg);
        else { fprintf(stderr, "uso: carga [-p prioridad] [-s segundos] [-n hilos]\n"); return 2; }
    }
    if (n < 1) n = 1;
    if (n > 64) n = 64;
    comun_iniciar("carga");
    registro("%d hilos a prioridad %d ocupan toda la CPU durante %.0f s", n, prio, seg);
    fin = reloj_mono() + seg;

    pthread_t h[64];
    pthread_attr_t at;
    pthread_attr_init(&at);
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = prio;
    pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&at, SCHED_FIFO);
    pthread_attr_setschedparam(&at, &sp);
    int creados = 0;
    for (int i = 0; i < n; i++) {
        int e = pthread_create(&h[i], &at, quemar, NULL);
        if (e) { fprintf(stderr, "carga: hilo %d: %s\n", i, strerror(e)); break; }
        creados++;
    }
    pthread_attr_destroy(&at);
    for (int i = 0; i < creados; i++) pthread_join(h[i], NULL);
    registro("Fin de la carga");
    return 0;
}
