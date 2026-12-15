/* comun.c: reloj, registro, estado compartido del torniquete y manguito. */
#include "comun.h"
#include "piezas.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <secpol/secpol.h>

const caso_t *caso;

static const char *pieza = "?";
static double t0, vel = 1;

static double leer(clockid_t c)
{
    struct timespec ts;
    clock_gettime(c, &ts);
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

double reloj_mono(void) { return leer(CLOCK_MONOTONIC); }
double reloj_real(void) { return leer(CLOCK_REALTIME); }
double reloj_sim(void)  { return (reloj_mono() - t0) * vel; }
double reloj_t0(void)   { return t0; }
double reloj_velocidad(void) { return vel; }
void   reloj_fijar(double t0_mono, double v) { t0 = t0_mono; vel = v > 0 ? v : 1; }

void dormir(double s)
{
    struct timespec ts = { (time_t)s, (long)((s - (double)(time_t)s) * 1e9) };
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {}
}

static pids_t *abrir_pids(int crear)
{
    int fd = shm_open(PIDS_SHM, O_RDWR | (crear ? O_CREAT | O_TRUNC : 0), 0600);
    if (fd == -1) return NULL;
    if (crear && ftruncate(fd, sizeof(pids_t)) == -1) { close(fd); return NULL; }
    void *m = mmap(NULL, sizeof(pids_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    return m == MAP_FAILED ? NULL : (pids_t *)m;
}

static pids_t *tabla;
static pids_t *tabla_pids(void) { if (!tabla) tabla = abrir_pids(0); return tabla; }

int pids_crear(void)
{
    shm_unlink(PIDS_SHM);
    pids_t *t = tabla = abrir_pids(1);
    if (!t) return -1;
    memset(t, 0, sizeof *t);
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&t->cerrojo, &a);
    pthread_mutexattr_destroy(&a);
    return 0;
}

static void pid_apuntar(const char *nombre)
{
    pids_t *t = tabla_pids();
    if (!t) return;
    pthread_mutex_lock(&t->cerrojo);
    int libre = -1, i;
    for (i = 0; i < PIDS_MAX; i++) {
        if (!strncmp(t->e[i].nombre, nombre, sizeof t->e[i].nombre)) break;
        if (libre < 0 && !t->e[i].nombre[0]) libre = i;
    }
    if (i == PIDS_MAX) i = libre;
    if (i >= 0) {
        snprintf(t->e[i].nombre, sizeof t->e[i].nombre, "%s", nombre);
        t->e[i].pid = getpid();
        t->e[i].arranques++;
    }
    pthread_mutex_unlock(&t->cerrojo);
}

static pid_entrada_t *buscar(const char *nombre, pid_entrada_t *copia)
{
    pids_t *t = tabla_pids();
    if (!t) return NULL;
    pid_entrada_t *r = NULL;
    pthread_mutex_lock(&t->cerrojo);
    for (int i = 0; i < PIDS_MAX; i++)
        if (!strncmp(t->e[i].nombre, nombre, sizeof t->e[i].nombre)) { *copia = t->e[i]; r = copia; break; }
    pthread_mutex_unlock(&t->cerrojo);
    return r;
}

void pids_fijar(double t0_mono, double velocidad, const char *nombre_caso)
{
    pids_t *t = tabla_pids();
    if (!t) return;
    pthread_mutex_lock(&t->cerrojo);
    t->t0_mono = t0_mono;
    t->velocidad = velocidad;
    snprintf(t->caso, sizeof t->caso, "%s", nombre_caso);
    pthread_mutex_unlock(&t->cerrojo);
}

pid_t pid_de(const char *nombre) { pid_entrada_t c; return buscar(nombre, &c) ? c.pid : -1; }
unsigned arranques_de(const char *nombre) { pid_entrada_t c; return buscar(nombre, &c) ? c.arranques : 0; }

static mundo_t *abrir_mundo(int crear)
{
    int fd = shm_open(MUNDO_SHM, O_RDWR | (crear ? O_CREAT | O_TRUNC : 0), 0600);
    if (fd == -1) return NULL;
    if (crear && ftruncate(fd, sizeof(mundo_t)) == -1) { close(fd); return NULL; }
    void *m = mmap(NULL, sizeof(mundo_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    return m == MAP_FAILED ? NULL : (mundo_t *)m;
}

int mundo_compartido_crear(void)
{
    shm_unlink(MUNDO_SHM);
    mundo_t *m = abrir_mundo(1);
    if (!m) return -1;
    mundo = m;
    mundo_reiniciar();
    return 0;
}

void comun_iniciar(const char *p)
{
    /* Con política de seguridad, cada programa pasa a su tipo («torniquete»
     * da torniquete_t) antes de abrir canales o memoria compartida. Lo deciden
     * las reglas derive_type de qnx/imagen/medjay.secpol, así que vale igual si
     * lo lanzó medjay o si lo reinició HAM. Sin política no hace nada. */
    int tipo = secpol_transition_type(NULL, p, 0);
    int err_tipo = errno;
    pieza = p;
    pid_apuntar(p);
    mundo_t *mu = abrir_mundo(0);
    if (mu) mundo = mu;
    const char *c = getenv("MEDJAY_CASO");
    if (c) caso = caso_por_nombre(c);
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *s = getenv("MEDJAY_T0_NS");
    t0 = s ? (double)strtoull(s, NULL, 10) / 1e9 : reloj_mono();
    s = getenv("MEDJAY_VELOCIDAD");
    vel = s ? atof(s) : 1;
    if (vel <= 0) vel = 1;
    /* HAM no pasa el entorno del lanzador: el reloj y el caso están en la tabla */
    pids_t *tp = tabla_pids();
    if (!getenv("MEDJAY_T0_NS") && tp && tp->velocidad > 0) {
        t0 = tp->t0_mono;
        vel = tp->velocidad;
        if (!caso) caso = caso_por_nombre(tp->caso);
    }
    if (tipo != 0 && err_tipo != ENOTSUP)
        registro("secpol: cannot switch to my type (%s); keeping the parent's type", strerror(err_tipo));
}

const char *nombre_visible(const char *p)
{
    static const char *const TABLA[][2] = {
        { "torniquete", "tourniquet" }, { "vuelo", "flight" },     { "radio", "radio" },
        { "ia", "ai" },                 { "navegacion", "navigation" }, { "medjay", "medjay" },
        { "mision", "mission" },        { "aviso", "alert" },      { "monitor", "monitor" },
        { "buscador", "search" },       { "cofre", "kitbox" },     { "registro", "log" },
        { "estacion", "station" },      { "escena", "scene" },     { "carga", "load" },
        { "pixhawk", "pixhawk" },       { "lidar", "lidar" },      { "manguito", "cuff" },
        { "intruso", "intruder" },      { "enlace", "link" },      { "piloto", "pilot" },
        { "mundo", "world" },           { "triaje", "triage" },    { "claves", "keys" },
    };
    if (!p) return "?";
    for (size_t i = 0; i < sizeof TABLA / sizeof TABLA[0]; i++)
        if (!strcmp(p, TABLA[i][0])) return TABLA[i][1];
    return p;
}

static void vregistro(double t, const char *fmt, va_list ap)
{
    char txt[400];
    vsnprintf(txt, sizeof txt, fmt, ap);
    printf("[%-10s %7.1f s] %s\n", nombre_visible(pieza), t, txt);
}

void registro(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vregistro(reloj_sim(), fmt, ap); va_end(ap);
}

void registro_en(double t, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vregistro(t, fmt, ap); va_end(ap);
}

int escenario_por_nombre(const char *n)
{
    if (!strcmp(n, "hemorragia")) return ESC_HEMORRAGIA;
    if (!strcmp(n, "neumotorax")) return ESC_NEUMOTORAX;
    if (!strcmp(n, "shock"))      return ESC_SHOCK;
    if (!strcmp(n, "falsa"))      return ESC_FALSA_ALARMA;
    return -1;
}

estado_tq_t *estado_tq_abrir(int crear)
{
    int fd = shm_open(ESTADO_TQ_SHM, O_RDWR | (crear ? O_CREAT : 0), 0600);
    if (fd == -1) return NULL;
    if (crear && ftruncate(fd, sizeof(estado_tq_t)) == -1) { close(fd); return NULL; }
    void *p = mmap(NULL, sizeof(estado_tq_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    return p == MAP_FAILED ? NULL : (estado_tq_t *)p;
}

int manguito_hablar(int *coid, uint16_t orden, manguito_pide_t *p, manguito_responde_t *r)
{
    manguito_responde_t basura;
    if (!r) r = &basura;
    p->cab.tipo = MEDJAY_TIPO_MANGUITO;
    p->cab.subtipo = orden;
    for (int intento = 0; intento < 2; intento++) {
        if (*coid == -1) {
            *coid = name_open(MANGUITO_NOMBRE, 0);
            if (*coid == -1) return -1;
        }
        if (MsgSend(*coid, p, sizeof *p, r, sizeof *r) != -1) return 0;
        name_close(*coid);
        *coid = -1;
    }
    return -1;
}
