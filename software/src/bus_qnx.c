/* bus_qnx.c: el bus de bus.h entre procesos de QNX.
 *
 * Cada pieza es un proceso registrado como "medjay_<pieza>" con name_attach().
 * Publicar un mensaje es mandárselo con MsgSend() a cada pieza de su ruta
 * (src/rutas.c).
 *
 * Para que dos procesos que se mandan mensajes el uno al otro no se bloqueen
 * nunca, cada proceso tiene un hilo receptor que solo hace MsgReceive(),
 * guarda el mensaje en una cola y contesta con MsgReply() al momento. El hilo
 * receptor nunca envía. Las piezas leen la cola con bus_repartir() o
 * bus_esperar() desde su propio hilo, igual que en el PC.
 *
 * Si el destino se ha caído y HAM lo ha reiniciado, la conexión vieja falla:
 * se cierra, se vuelve a abrir con name_open() y se reintenta una vez. */
#include "bus.h"
#include "cabecera_qnx.h"
#include "rutas.h"
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#define COLA_MAX 256
#define SUSC_MAX 32

enum { SUB_MENSAJE = 1, SUB_SALIR = 2 };

typedef struct {
    cabecera_t cab;
    uint32_t relleno;
    mensaje_t m;
} trama_bus_t;

typedef union {
    cabecera_t cab;          /* también vale para leer el tipo de _IO_CONNECT */
    struct _pulse pulso;
    trama_bus_t bus;
} recibido_t;

/* cola de llegada: la llena el hilo receptor y la vacía bus_repartir() */
static pthread_mutex_t cerrojo = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t llegada;
static mensaje_t cola[COLA_MAX];
static int cabeza, cuenta, perdidos;

static struct { tipo_msg_t tipo; manejador_t f; void *ctx; } susc[SUSC_MAX];
static int nsusc;

static int yo = -1;
static name_attach_t *adjunto;
static pthread_t hilo_receptor;
static volatile sig_atomic_t salir;

/* conexiones abiertas con las demás piezas */
static pthread_mutex_t cerrojo_envio = PTHREAD_MUTEX_INITIALIZER;
static struct { int coid; double reintento; } dest[P__TOTAL];

static pthread_once_t una_vez = PTHREAD_ONCE_INIT;

static double ahora(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void preparar(void)
{
    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
    pthread_cond_init(&llegada, &ca);
    pthread_condattr_destroy(&ca);
    for (int i = 0; i < P__TOTAL; i++) { dest[i].coid = -1; dest[i].reintento = 0; }
}

static int encolar(const mensaje_t *m)
{
    int ok;
    pthread_mutex_lock(&cerrojo);
    ok = cuenta < COLA_MAX;
    if (ok) {
        cola[(cabeza + cuenta) % COLA_MAX] = *m;
        cuenta++;
        pthread_cond_signal(&llegada);
    } else perdidos++;
    pthread_mutex_unlock(&cerrojo);
    return ok ? 0 : -1;
}

static void *receptor(void *arg)
{
    (void)arg;
    recibido_t r;
    for (;;) {
        rcvid_t rcvid = MsgReceive(adjunto->chid, &r, sizeof r, NULL);
        if (rcvid == -1) {
            if (errno == EINTR) continue;
            break;                                   /* canal cerrado: bus_cerrar() */
        }
        if (rcvid == 0) {                            /* pulso del sistema */
            if (r.pulso.code == _PULSE_CODE_DISCONNECT) ConnectDetach(r.pulso.scoid);
            continue;
        }
        if (r.cab.tipo == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }   /* name_open() */
        if (r.cab.tipo != MEDJAY_TIPO_BUS) { MsgError(rcvid, ENOSYS); continue; }
        if (r.cab.subtipo == SUB_SALIR) {
            salir = 1;
            pthread_mutex_lock(&cerrojo); pthread_cond_signal(&llegada); pthread_mutex_unlock(&cerrojo);
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if ((int)r.bus.m.tipo <= 0 || (int)r.bus.m.tipo >= MSG__TOTAL) { MsgError(rcvid, EINVAL); continue; }
        if (encolar(&r.bus.m) == 0) MsgReply(rcvid, EOK, NULL, 0);
        else MsgError(rcvid, EAGAIN);
    }
    return NULL;
}

static void al_senal(int s) { (void)s; salir = 1; }

int bus_abrir(const char *pieza)
{
    pthread_once(&una_vez, preparar);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = al_senal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    if (!pieza) return 0;                            /* solo envía */

    yo = pieza_por_nombre(pieza);
    if (yo < 0) { fprintf(stderr, "bus: no existe la pieza «%s»\n", pieza); return -1; }
    char nombre[48];
    snprintf(nombre, sizeof nombre, "medjay_%s", pieza);
    adjunto = name_attach(NULL, nombre, 0);
    if (!adjunto) { perror("bus: name_attach"); return -1; }
    if (pthread_create(&hilo_receptor, NULL, receptor, NULL) != 0) {
        fprintf(stderr, "bus: no puedo crear el hilo receptor\n");
        name_detach(adjunto, 0); adjunto = NULL;
        return -1;
    }
    return 0;
}

void bus_cerrar(void)
{
    pthread_mutex_lock(&cerrojo_envio);
    for (int p = 0; p < P__TOTAL; p++)
        if (dest[p].coid != -1) { name_close(dest[p].coid); dest[p].coid = -1; }
    pthread_mutex_unlock(&cerrojo_envio);
    if (adjunto) { name_detach(adjunto, 0); adjunto = NULL; }
    if (perdidos) fprintf(stderr, "bus: %d mensajes perdidos por cola llena\n", perdidos);
}

void bus_iniciar(void)
{
    pthread_once(&una_vez, preparar);
    pthread_mutex_lock(&cerrojo);
    cabeza = cuenta = 0;
    nsusc = 0;
    pthread_mutex_unlock(&cerrojo);
}

int bus_suscribir(tipo_msg_t tipo, manejador_t f, void *ctx)
{
    if (nsusc >= SUSC_MAX) return -1;
    susc[nsusc].tipo = tipo; susc[nsusc].f = f; susc[nsusc].ctx = ctx; nsusc++;
    return 0;
}

static int conectar(int p)
{
    if (dest[p].coid != -1) return dest[p].coid;
    double t = ahora();
    if (t < dest[p].reintento) return -1;            /* no está: no insistir más de una vez por segundo */
    char nombre[48];
    snprintf(nombre, sizeof nombre, "medjay_%s", NOMBRE_PIEZA[p]);
    int coid = name_open(nombre, 0);
    if (coid == -1) { dest[p].reintento = t + 1.0; return -1; }
    dest[p].coid = coid;
    return coid;
}

static int enviar(int p, uint16_t subtipo, const mensaje_t *m)
{
    trama_bus_t tr;
    memset(&tr, 0, sizeof tr);
    tr.cab.tipo = MEDJAY_TIPO_BUS;
    tr.cab.subtipo = subtipo;
    if (m) tr.m = *m;
    int r = -1;
    pthread_mutex_lock(&cerrojo_envio);
    for (int intento = 0; intento < 2 && r != 0; intento++) {
        int coid = conectar(p);
        if (coid == -1) break;
        if (MsgSend(coid, &tr, sizeof tr, NULL, 0) != -1) r = 0;
        else if (errno == EAGAIN) break;             /* tiene la cola llena */
        else { name_close(coid); dest[p].coid = -1; dest[p].reintento = 0; }   /* se reinició: reconecta */
    }
    pthread_mutex_unlock(&cerrojo_envio);
    return r;
}

int bus_publicar(const mensaje_t *m)
{
    if ((int)m->tipo <= 0 || (int)m->tipo >= MSG__TOTAL) return -1;
    pthread_once(&una_vez, preparar);
    int fallos = 0;
    for (int p = 0; p < P__TOTAL; p++) {
        if (!(RUTAS[m->tipo] & (1u << p))) continue;
        if (p == yo) fallos += encolar(m) != 0;
        else fallos += enviar(p, SUB_MENSAJE, m) != 0;
    }
    return fallos ? -1 : 0;
}

int bus_repartir(void)
{
    int entregados = 0;
    for (;;) {
        mensaje_t m;
        pthread_mutex_lock(&cerrojo);
        if (cuenta == 0) { pthread_mutex_unlock(&cerrojo); break; }
        m = cola[cabeza];
        cabeza = (cabeza + 1) % COLA_MAX;
        cuenta--;
        pthread_mutex_unlock(&cerrojo);
        for (int i = 0; i < nsusc; i++)
            if (susc[i].tipo == m.tipo) { susc[i].f(&m, susc[i].ctx); entregados++; }
    }
    return entregados;
}

int bus_esperar(double segundos)
{
    pthread_once(&una_vez, preparar);
    struct timespec fin;
    clock_gettime(CLOCK_MONOTONIC, &fin);
    long long ns = fin.tv_nsec + (long long)(segundos * 1e9);
    fin.tv_sec += (time_t)(ns / 1000000000LL);
    fin.tv_nsec = (long)(ns % 1000000000LL);
    pthread_mutex_lock(&cerrojo);
    while (cuenta == 0 && !salir)
        if (pthread_cond_timedwait(&llegada, &cerrojo, &fin) == ETIMEDOUT) break;
    pthread_mutex_unlock(&cerrojo);
    return bus_repartir();
}

int bus_salida_pedida(void) { return salir != 0; }

int bus_pedir_salida(const char *pieza)
{
    int p = pieza_por_nombre(pieza);
    if (p < 0) return -1;
    pthread_once(&una_vez, preparar);
    return enviar(p, SUB_SALIR, NULL);
}
