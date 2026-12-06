/* vuelo: el ordenador de a bordo (QNX) hablando con la Pixhawk por MAVLink.
 *
 *   vuelo [-n] [-p prioridad]
 *
 * Hilos:
 *   lazo       SCHED_SPORADIC a prioridad 45 (5 ms garantizados cada 20 ms):
 *              cada 20 ms pasa las órdenes de la misión a MAVLink, escribe en
 *              /dev/pixhawk, lee la telemetría y vigila que la Pixhawk conteste.
 *              «El de vuelo tiene la CPU reservada pase lo que pase.»
 *   principal  prioridad normal: publica MSG_TELEMETRIA a 5 Hz en el bus.
 *   receptor   el del bus: recibe las órdenes de la misión.
 *
 * La última orden se guarda en memoria compartida: si el proceso cae y HAM lo
 * reinicia, sigue sabiendo qué está haciendo la Pixhawk (que no se ha enterado). */
#include "bus.h"
#include "comun.h"
#include "mavlink.h"
#include "piezas.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>

#define PERIODO_NS     20000000L
#define PRESUPUESTO_NS  5000000L
#define LLEGADA_M      30.0

typedef struct {
    uint32_t magia;
    uint32_t arranques;
    msg_orden_vuelo_t orden;     /* la última que se mandó a la Pixhawk */
} estado_vuelo_t;

static estado_vuelo_t *est;
static int fd = -1, sin_rt, prio = 45;
static uint8_t seq;
static mav_lector_t lector;

/* órdenes que llegan del bus (las deja el manejador, las manda el lazo) */
static msg_orden_vuelo_t pendientes[8];
static int npend;

/* lo que el lazo sabe de la Pixhawk */
static pthread_mutex_t cerrojo = PTHREAD_MUTEX_INITIALIZER;
static msg_telemetria_t tel;
static mav_gps_t gps;              /* GPS crudo de la Pixhawk (con el desvío si lo falsean) */
static int hay_gps;
static double ult_hb_px4 = -1, retraso_max_us;
static int hay_tel, sin_px4;
static long ciclos, perdidos, acks;

static void al_orden(const mensaje_t *m, void *ctx)
{
    (void)ctx;
    if (npend < 8) pendientes[npend++] = m->u.orden_vuelo;
}

static void sumar_ns(struct timespec *t, long ns)
{
    t->tv_nsec += ns;
    while (t->tv_nsec >= 1000000000L) { t->tv_nsec -= 1000000000L; t->tv_sec++; }
}

static int cumplida(const msg_orden_vuelo_t *o, const msg_telemetria_t *t)
{
    switch (o->orden) {
    case ORD_ARMAR: return t->armado;
    case ORD_DESARMAR: return !t->armado;
    case ORD_DESPEGAR: case ORD_ESTACIONARIO: case ORD_TRANSICION_ALA: return fabsf(t->alt_m - o->alt_m) < 0.5f;
    case ORD_ATERRIZAR: return t->alt_m < 0.5f;
    case ORD_IR_A: return distancia_m(t->lat, t->lon, o->lat, o->lon) < LLEGADA_M;
    }
    return 0;
}

static void leer_pixhawk(void)
{
    uint8_t buf[2048];
    mav_msg_t m;
    for (;;) {
        ssize_t r = read(fd, buf, sizeof buf);
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; i++) {
            if (!mav_leer_byte(&lector, buf[i], &m)) continue;
            pthread_mutex_lock(&cerrojo);
            switch (m.msgid) {
            case MAV_HEARTBEAT: {
                mav_heartbeat_t h;
                mav_leer_heartbeat(&m, &h);
                tel.armado = (h.base_mode & MAV_MODE_FLAG_SAFETY_ARMED) != 0;
                tel.modo = (uint8_t)h.custom_mode;      /* la Pixhawk simulada pone aquí su modo */
                ult_hb_px4 = reloj_sim();
                break; }
            case MAV_GLOBAL_POSITION_INT: {
                mav_posicion_t p;
                mav_leer_posicion(&m, &p);
                tel.lat = p.lat / 1e7; tel.lon = p.lon / 1e7;
                tel.alt_m = p.relative_alt / 1000.0f;
                tel.vel_ms = sqrtf((float)p.vx * p.vx + (float)p.vy * p.vy) / 100.0f;
                hay_tel = 1;
                break; }
            case MAV_GPS_RAW_INT:
                mav_leer_gps(&m, &gps);
                hay_gps = 1;
                break;
            case MAV_BATTERY_STATUS: {
                mav_bateria_t b;
                mav_leer_bateria(&m, &b);
                tel.energia_wh = (float)(PERFIL_ALA_FURTIVA.energia_util_wh - b.energy_consumed / 36.0);
                tel.potencia_w = b.current_battery / 100.0f * b.voltage0 / 1000.0f;
                break; }
            case MAV_COMMAND_ACK: {
                mav_command_ack_t a;
                mav_leer_command_ack(&m, &a);
                acks++;
                if (a.result != MAV_RESULT_ACCEPTED) registro("La Pixhawk rechaza el comando %u (resultado %u)", a.command, a.result);
                break; }
            default: break;
            }
            pthread_mutex_unlock(&cerrojo);
        }
    }
}

static void *lazo(void *arg)
{
    (void)arg;
    struct timespec sig, ya;
    clock_gettime(CLOCK_MONOTONIC, &sig);
    double prox_hb = 0;
    uint8_t tr[2 * MAV_TRAMA_MAX];
    while (!bus_salida_pedida()) {
        sumar_ns(&sig, PERIODO_NS);
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &sig, NULL) == EINTR) {}
        clock_gettime(CLOCK_MONOTONIC, &ya);
        double retraso = ((double)(ya.tv_sec - sig.tv_sec) * 1e9 + (double)(ya.tv_nsec - sig.tv_nsec)) / 1e3;
        if (retraso > PERIODO_NS / 1e3) { perdidos++; sig = ya; }
        if (retraso > retraso_max_us) retraso_max_us = retraso;
        ciclos++;

        npend = 0;
        bus_repartir();
        for (int i = 0; i < npend; i++) {
            size_t n = mav_desde_orden(tr, &seq, &pendientes[i]);
            /* la fuente de navegación no es una orden de vuelo: no tapa la última */
            if (n && write(fd, tr, n) == (ssize_t)n && pendientes[i].orden != ORD_FUENTE_NAV) est->orden = pendientes[i];
        }
        if (reloj_sim() >= prox_hb) {
            prox_hb = reloj_sim() + 1;
            mav_heartbeat_t h = { 0, MAV_TYPE_ONBOARD_CONTROLLER, MAV_AUTOPILOT_INVALID, 0, 4 };
            size_t n = mav_heartbeat(tr, seq++, MAV_SYS_QNX, MAV_COMP_QNX, &h);
            if (write(fd, tr, n) != (ssize_t)n) {}
        }
        leer_pixhawk();

        pthread_mutex_lock(&cerrojo);
        tel.orden = est->orden.orden;
        tel.en_posicion = (uint8_t)(hay_tel && cumplida(&est->orden, &tel));
        int callada = ult_hb_px4 >= 0 && reloj_sim() - ult_hb_px4 > 3 * reloj_velocidad();
        pthread_mutex_unlock(&cerrojo);
        if (callada != sin_px4) {
            sin_px4 = callada;
            registro(callada ? "¡La Pixhawk no contesta! (sin HEARTBEAT)" : "La Pixhawk vuelve a contestar");
        }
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
        sp.sched_ss_low_priority = 8;
        sp.sched_ss_max_repl = 5;
        sp.sched_ss_repl_period.tv_nsec = PERIODO_NS;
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
        else { fprintf(stderr, "uso: vuelo [-n] [-p prioridad]\n"); return 2; }
    }
    comun_iniciar("vuelo");

    int sfd = shm_open("/medjay_vuelo", O_RDWR | O_CREAT, 0600);
    if (sfd == -1 || ftruncate(sfd, sizeof *est) == -1) { perror("vuelo: memoria compartida"); return 1; }
    est = mmap(NULL, sizeof *est, PROT_READ | PROT_WRITE, MAP_SHARED, sfd, 0);
    close(sfd);
    if (est == MAP_FAILED) { perror("vuelo: mmap"); return 1; }
    if (est->magia != 0x4D4A564Cu) { memset(est, 0, sizeof *est); est->magia = 0x4D4A564Cu; }
    est->arranques++;

    for (int i = 0; i < 100 && fd == -1; i++) {                  /* hasta 5 s a que aparezca la Pixhawk */
        fd = open("/dev/pixhawk", O_RDWR);
        if (fd == -1) dormir(0.05);
    }
    if (fd == -1) { perror("vuelo: /dev/pixhawk"); return 1; }

    if (bus_abrir("vuelo") != 0) return 1;
    bus_suscribir(MSG_ORDEN_VUELO, al_orden, NULL);

    pthread_t h;
    int e = crear_lazo(&h);
    if (e != 0 && !sin_rt) {
        fprintf(stderr, "vuelo: sin SCHED_SPORADIC (%s); sigo sin tiempo real\n", strerror(e));
        sin_rt = 1;
        e = crear_lazo(&h);
    }
    if (e != 0) { fprintf(stderr, "vuelo: no puedo crear el lazo (%s)\n", strerror(e)); return 1; }
    if (est->arranques > 1) registro("Reiniciado (arranque %u): la Pixhawk sigue con la última orden; retomo la telemetría", est->arranques);
    else registro("Conectado a /dev/pixhawk por MAVLink v2; lazo a 50 Hz %s", sin_rt ? "SIN tiempo real" : "con SCHED_SPORADIC (prioridad 45)");

    while (!bus_salida_pedida()) {
        dormir(0.2);
        pthread_mutex_lock(&cerrojo);
        msg_telemetria_t t = tel;
        int hay = hay_tel;
        pthread_mutex_unlock(&cerrojo);
        if (!hay) continue;
        t.t = (float)reloj_sim();
        mensaje_t m = { .tipo = MSG_TELEMETRIA };
        m.u.telemetria = t;
        bus_publicar(&m);

        /* lo que ven los sensores: el GPS de la Pixhawk y la cámara de a bordo.
         * La cámara está simulada: su odometría visual sale del mundo. */
        mensaje_t s = { .tipo = MSG_SENSORES_NAV };
        s.u.sensores.t = t.t;
        pthread_mutex_lock(&cerrojo);
        s.u.sensores.gps_fix = (uint8_t)(hay_gps && gps.fix_type >= 3);
        s.u.sensores.gps_lat = gps.lat / 1e7;
        s.u.sensores.gps_lon = gps.lon / 1e7;
        pthread_mutex_unlock(&cerrojo);
        s.u.sensores.vis_ok = (uint8_t)(mundo->visual_ok && t.alt_m > 5);
        s.u.sensores.vis_lat = mundo->dron_lat;
        s.u.sensores.vis_lon = mundo->dron_lon;
        bus_publicar(&s);
    }
    pthread_join(h, NULL);
    registro("Fin. %ld ciclos, %ld perdidos, retraso máximo al despertar %.0f µs; %ld COMMAND_ACK; tramas buenas %u, malas %u",
             ciclos, perdidos, retraso_max_us, acks, lector.buenas, lector.malas);
    close(fd);
    bus_cerrar();
    return 0;
}
