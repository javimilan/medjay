/* pixhawk: hace de controladora de vuelo (Pixhawk con PX4) para el hackathon.
 *
 *   pixhawk [-v viento_m_s]
 *
 * Es un resource manager: aparece como /dev/pixhawk, igual que el puerto serie
 * (TELEM2) por el que el ordenador de a bordo habla con la Pixhawk de verdad.
 *   - Lo que se escribe son tramas MAVLink v2: órdenes (COMMAND_LONG y
 *     SET_POSITION_TARGET_GLOBAL_INT) y el HEARTBEAT del ordenador de a bordo.
 *   - Lo que se lee es la telemetría en MAVLink: HEARTBEAT, GLOBAL_POSITION_INT,
 *     BATTERY_STATUS, EXTENDED_SYS_STATE y los COMMAND_ACK.
 * El vuelo lo hace piloto.c (el mismo modelo que en el PC), avanzado con el
 * reloj de la misión cada vez que alguien lee o escribe.
 *
 * Cuando haya Linux, esto se cambia por PX4 SITL sin tocar el proceso vuelo. */
#include "comun.h"
#include "mavlink.h"
#include "piezas.h"
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>

#define PASO_S       0.02
#define SALIDA_MAX   16384
#define VOLTIOS      44.4          /* 12S nominal */
#define ALT_BASE_M   200.0         /* altitud de la base sobre el nivel del mar (inventada) */

static resmgr_connect_funcs_t funcs_conexion;
static resmgr_io_funcs_t funcs_es;
static iofunc_attr_t atributos;

static piloto_t pil;
static double t_sim;               /* reloj de la misión al que va el modelo */
static uint8_t seq;
static uint8_t salida[SALIDA_MAX];
static size_t cabeza, cuenta;
static mav_lector_t lector;
static double prox_hb, prox_pos, prox_bat, prox_ext, prox_gps, ult_hb_qnx = -1;
static int sin_qnx;
static volatile sig_atomic_t salir;

static void al_senal(int s) { (void)s; salir = 1; }

static void encolar(const uint8_t *t, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (cuenta == SALIDA_MAX) { cabeza = (cabeza + 1) % SALIDA_MAX; cuenta--; }   /* nadie lee: tira lo viejo */
        salida[(cabeza + cuenta) % SALIDA_MAX] = t[i];
        cuenta++;
    }
}

static void telemetria(double t)
{
    uint8_t tr[MAV_TRAMA_MAX];
    msg_telemetria_t tm;
    piloto_telemetria(&pil, t, &tm);
    if (t >= prox_hb) {
        prox_hb = t + 1;
        mav_heartbeat_t h = { tm.modo, MAV_TYPE_VTOL_FIXEDROTOR, MAV_AUTOPILOT_PX4,
                              (uint8_t)(1 | (tm.armado ? MAV_MODE_FLAG_SAFETY_ARMED : 0)), tm.armado ? 4 : 3 };
        encolar(tr, mav_heartbeat(tr, seq++, MAV_SYS_PIXHAWK, MAV_COMP_PIXHAWK, &h));
    }
    if (t >= prox_pos) {
        prox_pos = t + 0.1;
        mav_posicion_t p;
        memset(&p, 0, sizeof p);
        p.time_boot_ms = (uint32_t)(t * 1000);
        p.lat = (int32_t)lround(tm.lat * 1e7);
        p.lon = (int32_t)lround(tm.lon * 1e7);
        p.relative_alt = (int32_t)lround(tm.alt_m * 1000);
        p.alt = (int32_t)lround((tm.alt_m + ALT_BASE_M) * 1000);
        p.vx = (int16_t)lround(tm.vel_ms * 100);                 /* m/s ×100 (rumbo aparte) */
        encolar(tr, mav_posicion(tr, seq++, MAV_SYS_PIXHAWK, MAV_COMP_PIXHAWK, &p));
    }
    if (t >= prox_bat) {
        prox_bat = t + 0.5;
        double gastada = pil.v.p.energia_util_wh - tm.energia_wh;
        mav_bateria_t b = { 0, (int32_t)lround(gastada * 36), (int16_t)lround(tm.potencia_w / VOLTIOS * 100),
                            (uint16_t)lround(VOLTIOS * 1000), (int8_t)lround(100 * tm.energia_wh / pil.v.p.energia_util_wh) };
        encolar(tr, mav_bateria(tr, seq++, MAV_SYS_PIXHAWK, MAV_COMP_PIXHAWK, &b));
    }
    if (t >= prox_gps) {                                         /* GPS crudo, con el desvío si lo falsean */
        prox_gps = t + 0.2;
        msg_sensores_nav_t s;
        piloto_sensores(&pil, t, &s);
        mav_gps_t g;
        memset(&g, 0, sizeof g);
        g.time_usec = (uint64_t)(t * 1e6);
        g.fix_type = s.gps_fix ? 3 : 0;
        g.satellites = s.gps_fix ? 14 : 0;
        g.lat = (int32_t)lround(s.gps_lat * 1e7);
        g.lon = (int32_t)lround(s.gps_lon * 1e7);
        g.alt = (int32_t)lround((tm.alt_m + ALT_BASE_M) * 1000);
        g.eph = g.epv = s.gps_fix ? 80 : UINT16_MAX;
        g.vel = (uint16_t)lround(tm.vel_ms * 100);
        g.cog = UINT16_MAX;
        encolar(tr, mav_gps(tr, seq++, MAV_SYS_PIXHAWK, MAV_COMP_PIXHAWK, &g));
    }
    if (t >= prox_ext) {
        prox_ext = t + 0.5;
        mav_estado_ext_t e = {
            tm.modo == V_CRUCERO ? MAV_VTOL_STATE_FW : tm.modo == V_TRANSICION ? MAV_VTOL_STATE_TRANSITION_TO_FW : MAV_VTOL_STATE_MC,
            tm.alt_m < 0.5 ? MAV_LANDED_STATE_ON_GROUND : MAV_LANDED_STATE_IN_AIR };
        encolar(tr, mav_estado_ext(tr, seq++, MAV_SYS_PIXHAWK, MAV_COMP_PIXHAWK, &e));
    }
}

/* lleva el modelo hasta el reloj de la misión */
static void avanzar(void)
{
    double ahora = reloj_sim();
    while (t_sim + PASO_S <= ahora) {
        piloto_paso(&pil, PASO_S);
        t_sim += PASO_S;
        telemetria(t_sim);
    }
    if (ult_hb_qnx >= 0 && ahora - ult_hb_qnx > 3 * reloj_velocidad() && !sin_qnx) {
        sin_qnx = 1;
        registro("Sin HEARTBEAT del ordenador de a bordo: mantengo la última orden");
    }
}

static void recibir(const mav_msg_t *m)
{
    uint8_t tr[MAV_TRAMA_MAX];
    if (m->msgid == MAV_HEARTBEAT) {
        if (sin_qnx) registro("Vuelve el HEARTBEAT del ordenador de a bordo");
        sin_qnx = 0;
        ult_hb_qnx = reloj_sim();
        return;
    }
    msg_orden_vuelo_t o;
    uint16_t cmd;
    if (!mav_a_orden(m, &o, &cmd)) return;
    uint8_t resultado = MAV_RESULT_ACCEPTED;
    if (o.orden == 0) pil.v.alt_objetivo_m = o.alt_m;            /* DO_CHANGE_ALTITUDE */
    else if (o.orden == ORD_DESPEGAR && !pil.armado) resultado = MAV_RESULT_DENIED;
    else {
        piloto_orden(&pil, &o);
        static const char *const NOMBRE[] = { "", "armar", "despegar", "transición a ala", "ir a", "estacionario",
                                              "aterrizar", "desarmar", "situarse con" };
        static const char *const FUENTE[] = { " GPS", " la cámara (visual)", " inercial (a estima)" };
        registro("MAVLink: %s%s", o.orden < 9 ? NOMBRE[o.orden] : "?",
                 o.orden == ORD_IR_A ? " (SET_POSITION_TARGET_GLOBAL_INT)" : o.orden == ORD_FUENTE_NAV && o.fuente < 3 ? FUENTE[o.fuente] : "");
    }
    if (cmd != MAV_SET_POSITION_TARGET_GLOBAL_INT) {
        mav_command_ack_t a = { cmd, resultado };
        encolar(tr, mav_command_ack(tr, seq++, MAV_SYS_PIXHAWK, MAV_COMP_PIXHAWK, &a));
    }
}

static int es_leer(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (st != EOK) return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    avanzar();
    static uint8_t tmp[SALIDA_MAX];
    size_t n = msg->i.nbytes < cuenta ? msg->i.nbytes : cuenta;
    for (size_t i = 0; i < n; i++) tmp[i] = salida[(cabeza + i) % SALIDA_MAX];
    cabeza = (cabeza + n) % SALIDA_MAX;
    cuenta -= n;
    MsgReply(ctp->rcvid, (long)n, tmp, n);
    return _RESMGR_NOREPLY;
}

static int es_escribir(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (st != EOK) return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    avanzar();
    size_t total = msg->i.nbytes, hecho = 0;
    uint8_t buf[512];
    mav_msg_t m;
    while (hecho < total) {
        size_t k = total - hecho < sizeof buf ? total - hecho : sizeof buf;
        ssize_t r = resmgr_msgget(ctp, buf, k, sizeof msg->i + hecho);
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; i++) if (mav_leer_byte(&lector, buf[i], &m)) recibir(&m);
        hecho += (size_t)r;
    }
    _IO_SET_WRITE_NBYTES(ctp, hecho);
    return _RESMGR_NPARTS(0);
}

int main(int argc, char **argv)
{
    double viento = 0;
    int op;
    while ((op = getopt(argc, argv, "v:")) != -1) {
        if (op == 'v') viento = atof(optarg);
        else { fprintf(stderr, "uso: pixhawk [-v viento_m_s]\n"); return 2; }
    }
    comun_iniciar("pixhawk");
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = al_senal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (caso && viento == 0) viento = caso->viento;
    piloto_iniciar(&pil, &PERFIL_ALA_FURTIVA, BASE_LAT, BASE_LON, viento);
    t_sim = reloj_sim();
    pil.t = t_sim;                                      /* mismo reloj que el GPS falso del mundo */

    dispatch_t *dpp = dispatch_create();
    if (!dpp) { perror("pixhawk: dispatch_create"); return 1; }
    resmgr_attr_t ra;
    memset(&ra, 0, sizeof ra);
    ra.nparts_max = 1;
    ra.msg_max_size = 4096;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &funcs_conexion, _RESMGR_IO_NFUNCS, &funcs_es);
    funcs_es.read = es_leer;
    funcs_es.write = es_escribir;
    iofunc_attr_init(&atributos, S_IFCHR | 0666, NULL, NULL);
    if (resmgr_attach(dpp, &ra, "/dev/pixhawk", _FTYPE_ANY, 0, &funcs_conexion, &funcs_es, &atributos) == -1) {
        perror("pixhawk: resmgr_attach");
        return 1;
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    registro("Listo en /dev/pixhawk: Pixhawk simulada (PX4, VTOL), MAVLink v2, viento %.0f m/s", viento);
    while (!salir) {
        dispatch_context_t *c = dispatch_block(ctp);
        if (!c) { if (errno == EINTR) continue; perror("pixhawk: dispatch_block"); break; }
        ctp = c;
        dispatch_handler(ctp);
    }
    registro("Fin. Tramas MAVLink recibidas: %u buenas, %u con CRC malo", lector.buenas, lector.malas);
    return 0;
}
