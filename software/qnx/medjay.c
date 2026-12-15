/* medjay: el supervisor («el jefe»). Arranca todos los procesos para un caso,
 * pone bajo HAM a los críticos y al final da el resumen.
 *
 *   medjay [caso] [-x velocidad] [-n] [-s] [-m] [-p]
 *     caso  uno de src/casos.c (hemorragia20 por defecto); -h los enseña
 *     -x    velocidad de la misión (10: una misión de 13 min dura 80 s).
 *           El torniquete va siempre en tiempo real.
 *     -n    lazos sin tiempo real (para comparar con el proceso carga)
 *     -s    sin HAM: el propio lanzador reinicia a los que caigan
 *     -m    manual: el veto, la confirmación del kit y la revocación los da
 *           una persona desde la estación de tierra (estacion/servidor.py)
 *     -p    pruebas: desde la estación de tierra se puede matar un proceso
 *           vigilado y lanzar «carga» (para la demo; ver qnx/estacion.c)
 *
 * Procesos (cada uno aislado, se hablan por paso de mensajes):
 *   hardware simulado  manguito, pixhawk (/dev/pixhawk), lidar (/dev/lidar)
 *   vigilados por HAM  torniquete, vuelo, radio, ia, navegacion
 *   resto              registro, buscador, cofre, aviso, mision, escena, monitor
 * Los demás programas tienen que estar en la misma carpeta que medjay o en
 * el PATH. */
#include "bus.h"
#include "comun.h"
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/mman.h>
#include <sys/wait.h>
#ifdef CON_HAM
#include <ha/ham.h>
#include <sys/netmgr.h>
#endif

extern char **environ;

static char carpeta[PATH_MAX] = "";

/* ruta del programa: junto a medjay si se lanzó con ruta, y si no, del PATH */
static void ruta(const char *prog, char *dst, size_t n)
{
    int k = carpeta[0] ? snprintf(dst, n, "%s/%s", carpeta, prog) : snprintf(dst, n, "%s", prog);
    if (k < 0 || (size_t)k >= n) dst[0] = 0;        /* ruta demasiado larga: que falle al lanzar */
}

static pid_t lanzar(char *const argv[])
{
    char r[PATH_MAX];
    ruta(argv[0], r, sizeof r);
    pid_t pid;
    int e = carpeta[0] ? posix_spawn(&pid, r, NULL, NULL, argv, environ)
                       : posix_spawnp(&pid, r, NULL, NULL, argv, environ);
    if (e) { fprintf(stderr, "medjay: cannot launch %s: %s\n", r, strerror(e)); return -1; }
    return pid;
}

/* ---- los procesos que lanza ---- */
typedef struct {
    const char *nombre;
    char *argv[6];
    int vigilar;               /* si cae, HAM (o el lanzador) lo reinicia      */
    int bus;                   /* es pieza del bus: se le pide salir por él    */
    pid_t pid;
    char linea[PATH_MAX + 32]; /* línea completa para que HAM lo reinicie      */
#ifdef CON_HAM
    ham_entity_t *ham;
#endif
} proceso_t;

static proceso_t P[20];
static int np, con_ham;

static proceso_t *anadir(int vigilar, int bus, const char *nombre, const char *opcion)
{
    proceso_t *q = &P[np++];
    memset(q, 0, sizeof *q);
    q->nombre = nombre;
    q->argv[0] = (char *)nombre;
    q->argv[1] = (char *)opcion;
    q->vigilar = vigilar;
    q->bus = bus;
    char r[PATH_MAX], abs[PATH_MAX];
    ruta(nombre, r, sizeof r);
    snprintf(q->linea, sizeof q->linea, "%s%s%s", realpath(r, abs) ? abs : r, opcion ? " " : "", opcion ? opcion : "");
    return q;
}

#ifdef CON_HAM
static int ham_vigilar(proceso_t *q)
{
    char nombre[48];
    snprintf(nombre, sizeof nombre, "medjay_%s", q->nombre);
    q->ham = ham_attach(nombre, ND_LOCAL_NODE, q->pid, q->linea, 0);
    if (!q->ham) return -1;
    ham_condition_t *c = ham_condition(q->ham, CONDDEATH, "muerte", HREARMAFTERRESTART);
    ham_action_t *a = c ? ham_action_restart(c, "reinicio", q->linea, HREARMAFTERRESTART) : NULL;
    if (!a) {
        if (c) ham_condition_handle_free(c);
        ham_detach(q->ham, 0); ham_entity_handle_free(q->ham); q->ham = NULL;
        return -1;
    }
    ham_action_handle_free(a);
    ham_condition_handle_free(c);
    return 0;
}

static void ham_soltar(void)
{
    for (int i = 0; i < np; i++)
        if (P[i].ham) { ham_detach(P[i].ham, 0); ham_entity_handle_free(P[i].ham); P[i].ham = NULL; }
    if (con_ham) ham_disconnect(0);
}
#else
static int ham_vigilar(proceso_t *q) { (void)q; return -1; }
static void ham_soltar(void) {}
#endif

static void arrancar(proceso_t *q)
{
    q->pid = lanzar(q->argv);
    if (q->pid > 0 && q->vigilar && con_ham && ham_vigilar(q) != 0)
        registro("HAM refuses to watch %s; the launcher watches it", nombre_visible(q->nombre));
}

static proceso_t *por_pid(pid_t pid)
{
    for (int i = 0; i < np; i++) if (P[i].pid == pid) return &P[i];
    return NULL;
}

static void lista(void)
{
    fprintf(stderr, "usage: medjay [case] [-x speed] [-n] [-s] [-m] [-p]\nCases:\n");
    for (int i = 0; i < N_CASOS; i++) fprintf(stderr, "  %-14s %s\n", CASOS[i].nombre, CASOS[i].descripcion);
}

int main(int argc, char **argv)
{
    double vel = 10;
    int sin_rt = 0, sin_ham = 0, manual = 0, pruebas = 0, op;
    while ((op = getopt(argc, argv, "x:nsmph")) != -1) {
        if (op == 'x') vel = atof(optarg);
        else if (op == 'n') sin_rt = 1;
        else if (op == 's') sin_ham = 1;
        else if (op == 'm') manual = 1;
        else if (op == 'p') pruebas = 1;
        else { lista(); return 2; }
    }
    const caso_t *c = &CASOS[0];
    if (optind < argc && !(c = caso_por_nombre(argv[optind]))) { lista(); return 2; }
    if (vel <= 0) vel = 10;

    /* carpeta de los programas: la de medjay, con ruta o buscada en el PATH.
     * HAM necesita la ruta completa para poder reiniciar. */
    char tmp[PATH_MAX];
    if (strchr(argv[0], '/')) {
        if (realpath(argv[0], tmp)) {
            char *barra = strrchr(tmp, '/');
            if (barra) { *barra = 0; snprintf(carpeta, sizeof carpeta, "%s", tmp); }
        }
    } else {
        const char *path = getenv("PATH");
        char copia[1024];
        snprintf(copia, sizeof copia, "%s", path ? path : "/proc/boot");
        for (char *dir = strtok(copia, ":"); dir; dir = strtok(NULL, ":")) {
            int k = snprintf(tmp, sizeof tmp, "%s/%s", dir, argv[0]);
            if (k > 0 && (size_t)k < sizeof tmp && access(tmp, X_OK) == 0) { snprintf(carpeta, sizeof carpeta, "%s", dir); break; }
        }
    }

    /* reloj y caso comunes para todos los procesos */
    char txt[64];
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    snprintf(txt, sizeof txt, "%llu", (unsigned long long)ts.tv_sec * 1000000000ULL + (unsigned long long)ts.tv_nsec);
    setenv("MEDJAY_T0_NS", txt, 1);
    snprintf(txt, sizeof txt, "%g", vel);
    setenv("MEDJAY_VELOCIDAD", txt, 1);
    setenv("MEDJAY_CASO", c->nombre, 1);
    if (manual) setenv("MEDJAY_MANUAL", "1", 1);
    if (pruebas) setenv("MEDJAY_PRUEBAS", "1", 1); else unsetenv("MEDJAY_PRUEBAS");
    shm_unlink("/medjay_vuelo");
    shm_unlink(ESTADO_TQ_SHM);
    pids_crear();
    mundo_compartido_crear();
    comun_iniciar("medjay");
    pids_fijar(reloj_t0(), reloj_velocidad(), c->nombre);
    bus_abrir(NULL);                                 /* Ctrl+C y mandar «salir» a las piezas */

    registro("Case: %s · mission ×%g · loops %s · %s", c->descripcion, vel,
             sin_rt ? "WITHOUT real time" : "with SCHED_SPORADIC", sin_ham ? "no HAM" : "watched by HAM");
#ifdef CON_HAM
    if (!sin_ham) {
        con_ham = ham_connect(0) != -1;
        if (!con_ham) registro("HAM is not answering (is it running? «ham &»). The launcher watches them");
    }
#endif
    setenv("MEDJAY_HAM", con_ham ? "1" : "0", 1);     /* la estación de tierra dice quién los levanta */
    if (pruebas) registro("Test mode: the ground station can kill a watched process and run «carga»");
    const char *rt = sin_rt ? "-n" : NULL;

    /* 1. lo que en el dron es hardware: manguito, Pixhawk y LiDAR; y la caja negra */
    proceso_t *mg = anadir(0, 0, "manguito", NULL);
    proceso_t *px = anadir(0, 0, "pixhawk", NULL);
    proceso_t *lx = anadir(0, 0, "lidar", NULL);
    arrancar(mg);
    arrancar(px);
    arrancar(lx);
    if (mg->pid < 0 || px->pid < 0 || lx->pid < 0) return 1;
    arrancar(anadir(0, 1, "registro", NULL));
    for (int i = 0; i < 60; i++) {                   /* hasta 3 s a que se registren */
        int coid = name_open(MANGUITO_NOMBRE, 0);
        if (coid != -1) { name_close(coid); if (access("/dev/pixhawk", F_OK) == 0) break; }
        dormir(0.05);
    }

    /* 2. los procesos críticos, vigilados por HAM */
    arrancar(anadir(1, 1, "torniquete", rt));
    arrancar(anadir(1, 1, "vuelo", rt));
    arrancar(anadir(1, 1, "radio", NULL));
    arrancar(anadir(1, 1, "ia", NULL));
    arrancar(anadir(1, 1, "navegacion", NULL));
    if (con_ham) registro("HAM watches tourniquet, flight, radio, ai and navigation: if one dies, it restarts it");

    /* 3. el resto; el monitor el último para que nadie se pierda el primer mensaje */
    arrancar(anadir(0, 1, "buscador", NULL));
    arrancar(anadir(0, 1, "cofre", NULL));
    arrancar(anadir(0, 1, "aviso", NULL));
    arrancar(anadir(0, 1, "mision", NULL));
    arrancar(anadir(0, 1, "estacion", NULL));
    proceso_t *es = anadir(0, 1, "escena", NULL);
    arrancar(es);
    dormir(0.3);
    arrancar(anadir(0, 1, "monitor", NULL));
    for (int i = 0; i < np; i++) if (P[i].pid < 0) { bus_pedir_salida("escena"); break; }

    /* esperar a que la escena termine; sin HAM, el lanzador reinicia a los vigilados */
    while (!bus_salida_pedida()) {
        int st;
        pid_t p = waitpid(-1, &st, WNOHANG);
        proceso_t *q = p > 0 ? por_pid(p) : NULL;
        if (q == es) { es->pid = -1; break; }
        if (q) {
            q->pid = -1;
            if (q->vigilar && !con_ham) {
                double t0c = reloj_mono();
                q->pid = lanzar(q->argv);
                registro("%s died; the launcher restarts it in %.0f ms (pid %d)", nombre_visible(q->nombre),
                         (reloj_mono() - t0c) * 1000, (int)q->pid);
            }
        }
        if (p <= 0) dormir(0.05);
    }

    /* resumen del manguito antes de cerrar */
    int coid = -1;
    manguito_pide_t pide;
    manguito_responde_t r;
    memset(&pide, 0, sizeof pide);
    int hay = manguito_hablar(&coid, MG_ESTADO, &pide, &r) == 0;
    unsigned reinicios[20];
    for (int i = 0; i < np; i++) { unsigned a = arranques_de(P[i].nombre); reinicios[i] = a > 1 ? a - 1 : 0; }

    /* cerrar: primero soltar HAM para que no reinicie a nadie */
    ham_soltar();
    for (int i = np - 1; i >= 0; i--) if (P[i].bus) bus_pedir_salida(P[i].nombre);
    manguito_hablar(&coid, MG_SALIR, &pide, NULL);
    if (px->pid > 0) kill(px->pid, SIGTERM);
    if (lx->pid > 0) kill(lx->pid, SIGTERM);
    double limite = reloj_mono() + 3;
    while (reloj_mono() < limite && waitpid(-1, NULL, WNOHANG) >= 0) dormir(0.05);
    for (int i = 0; i < np; i++) {                   /* los que sigan, incluidos los que reinició HAM */
        pid_t p = pid_de(P[i].nombre);
        if (p > 0 && kill(p, 0) == 0) kill(p, SIGKILL);
        if (P[i].pid > 0 && kill(P[i].pid, 0) == 0) kill(P[i].pid, SIGKILL);
    }
    while (waitpid(-1, NULL, WNOHANG) > 0) {}
    shm_unlink(ESTADO_TQ_SHM);
    shm_unlink("/medjay_vuelo");
    shm_unlink(PIDS_SHM);
    shm_unlink(MUNDO_SHM);

    printf("\n=== Summary: %s ===\n", c->descripcion);
    if (hay && r.t_alcanza >= 0)
        printf("Tourniquet: reached pressure in %.1f s; %.1f %% of the time within ±10 mmHg; minimum %.0f mmHg; %.1f s below arterial occlusion\n",
               r.t_alcanza, r.pct_dentro, r.p_min, r.t_sangrando);
    else printf("Tourniquet: never applied\n");
    for (int i = 0; i < np; i++)
        if (reinicios[i]) printf("Restarts of %s: %u (%s)\n", nombre_visible(P[i].nombre), reinicios[i], con_ham ? "HAM" : "launcher");
    printf("Black box: /dev/shmem/medjay_caja_negra.log («registro -v» checks the hash chain)\n");
    return 0;
}
