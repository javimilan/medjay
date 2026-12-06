/* piloto.c: lo que hace la Pixhawk con PX4. Ejecuta las órdenes de vuelo sobre
 * el modelo de energía del ala furtiva (vuelo.c) y da telemetría.
 *
 * En el PC lo usa la simulación directamente. En QNX lo usa el proceso
 * pixhawk, que hace de controladora: recibe y contesta en MAVLink por
 * /dev/pixhawk, como haría la Pixhawk de verdad por su puerto serie.
 *
 * Posición: el piloto sabe dónde está de verdad el dron (n, e) y dónde CREE
 * estar (lo que da en la telemetría). La diferencia depende de la fuente:
 *   GPS       el error es el desvío si el enemigo falsea el GPS;
 *   visual    odometría visual de la cámara: error pequeño (lo manda QNX);
 *   inercial  sin GPS ni cámara: a estima, deriva el 2 % de lo recorrido.
 * Vuela hacia donde cree que está el destino, así que un GPS falso lo desvía.
 *
 * Geometría: plano local alrededor de la base (norte y este en metros).
 * El viento sopla del norte: de cara al ir hacia el norte, de cola al volver. */
#include "piezas.h"
#include "bus.h"
#include "mundo.h"
#include <math.h>
#include <string.h>

#define M_POR_GRADO   111195.0
#define LLEGADA_M     30.0     /* en crucero, radio en el que se da por llegado */
#define LLEGADA_HOVER 1.5      /* recolocándose en estacionario                 */
#define V_HOVER       5.0      /* m/s al recolocarse en estacionario            */
#define DERIVA_INS    0.02     /* inercial: 2 % de lo recorrido                 */
#define TELEMETRIA_S  0.1      /* cada cuánto publica en el PC (10 Hz)          */

static double cos_lat(const piloto_t *p) { return cos(p->base_lat * 3.14159265358979 / 180.0); }

void piloto_a_local(const piloto_t *p, double lat, double lon, double *n, double *e)
{
    *n = (lat - p->base_lat) * M_POR_GRADO;
    *e = (lon - p->base_lon) * M_POR_GRADO * cos_lat(p);
}

void piloto_a_global(const piloto_t *p, double n, double e, double *lat, double *lon)
{
    *lat = p->base_lat + n / M_POR_GRADO;
    *lon = p->base_lon + e / (M_POR_GRADO * cos_lat(p));
}

void piloto_iniciar(piloto_t *p, const perfil_t *perfil, double base_lat, double base_lon, double viento_ms)
{
    memset(p, 0, sizeof *p);
    vuelo_iniciar(&p->v, perfil, viento_ms);
    p->base_lat = base_lat;
    p->base_lon = base_lon;
    p->viento_ms = viento_ms;
    p->fuente = NAV_GPS;
}

void piloto_orden(piloto_t *p, const msg_orden_vuelo_t *o)
{
    vuelo_t *v = &p->v;
    if (o->orden == ORD_FUENTE_NAV) { p->fuente = o->fuente; return; }   /* no cambia lo que está haciendo */
    p->orden = o->orden;
    p->en_posicion = 0;
    p->ir = 0;
    switch (o->orden) {
    case ORD_ARMAR:          p->armado = 1; v->modo = V_SUELO; p->en_posicion = 1; break;
    case ORD_DESPEGAR:       if (p->armado) { v->modo = V_ESTACIONARIO; v->alt_objetivo_m = o->alt_m; } break;
    case ORD_TRANSICION_ALA: v->modo = V_TRANSICION; v->alt_objetivo_m = o->alt_m; break;
    case ORD_IR_A:
        /* en estacionario se recoloca despacio; si no, va en ala */
        if (v->modo != V_ESTACIONARIO) v->modo = V_CRUCERO;
        v->alt_objetivo_m = o->alt_m;
        piloto_a_local(p, o->lat, o->lon, &p->obj_n, &p->obj_e);
        p->ir = 1;
        break;
    case ORD_ESTACIONARIO:   v->modo = V_ESTACIONARIO; v->alt_objetivo_m = o->alt_m; break;
    case ORD_ATERRIZAR:      v->modo = V_ESTACIONARIO; v->alt_objetivo_m = 0; break;
    case ORD_DESARMAR:       if (v->alt_m < 0.5) { p->armado = 0; v->modo = V_SUELO; p->en_posicion = 1; } break;
    }
}

/* error de lo que cree la Pixhawk frente a la realidad, según la fuente */
static void actualizar_error(piloto_t *p, double avance)
{
    int gps = !mundo->gps_inhibido;
    int vis = mundo->visual_ok && p->v.alt_m > 5;
    if (p->fuente == NAV_VISUAL && vis) { p->err_n = 0; p->err_e = 0; p->ins = 0; return; }
    if (p->fuente == NAV_GPS && gps) {
        p->ins = 0;
        p->err_n = 0;
        p->err_e = mundo->gps_falso && p->t >= mundo->t_falso ? mundo->desvio_ms * (p->t - mundo->t_falso) : 0;
        return;
    }
    /* sin referencia: a estima; el error crece con lo recorrido */
    p->ins = 1;
    p->err_n += DERIVA_INS * avance * 0.8;
    p->err_e += DERIVA_INS * avance * 0.6;
}

void piloto_paso(piloto_t *p, double dt)
{
    vuelo_t *v = &p->v;
    p->t += dt;
    if (p->armado || v->modo != V_SUELO) {
        vuelo_paso(v, dt);                                  /* potencia, altura y energía */

        p->vel_ms = 0;
        double avance = 0;
        int hover = v->modo == V_ESTACIONARIO;
        if (p->ir && (v->modo == V_CRUCERO || hover)) {
            double cn = p->n + p->err_n, ce = p->e + p->err_e;    /* donde cree estar */
            double dn = p->obj_n - cn, de = p->obj_e - ce, d = sqrt(dn * dn + de * de);
            if (d > 0.01) {
                double un = dn / d, ue = de / d;
                double suelo = hover ? V_HOVER : v->p.v_crucero_ms - p->viento_ms * un;   /* viento del norte */
                if (suelo < 1) suelo = 1;
                avance = suelo * dt < d ? suelo * dt : d;
                p->n += un * avance;
                p->e += ue * avance;
                p->vel_ms = suelo;
            }
        }
        actualizar_error(p, avance);

        /* ¿ha cumplido la última orden? (según lo que cree) */
        double falta_alt = fabs(v->alt_objetivo_m - v->alt_m);
        switch (p->orden) {
        case ORD_DESPEGAR: case ORD_ESTACIONARIO: case ORD_TRANSICION_ALA:
            p->en_posicion = falta_alt < 0.5; break;
        case ORD_IR_A: {
            double dn = p->obj_n - (p->n + p->err_n), de = p->obj_e - (p->e + p->err_e);
            p->en_posicion = sqrt(dn * dn + de * de) < (hover ? LLEGADA_HOVER : LLEGADA_M) && (!hover || falta_alt < 0.5);
            break; }
        case ORD_ATERRIZAR:
            p->en_posicion = v->alt_m < 0.5; break;
        default: break;
        }
    }
    /* el dron de verdad, para los sensores simulados */
    piloto_a_global(p, p->n, p->e, &mundo->dron_lat, &mundo->dron_lon);
    mundo->dron_alt = (float)v->alt_m;
}

void piloto_telemetria(const piloto_t *p, double t, msg_telemetria_t *tm)
{
    memset(tm, 0, sizeof *tm);
    tm->t = (float)t;
    piloto_a_global(p, p->n + p->err_n, p->e + p->err_e, &tm->lat, &tm->lon);   /* lo que cree */
    tm->alt_m = (float)p->v.alt_m;
    tm->vel_ms = (float)p->vel_ms;
    tm->energia_wh = (float)p->v.energia_wh;
    tm->potencia_w = (float)(p->armado || p->v.modo != V_SUELO ? p->v.potencia_w : 0);
    tm->modo = (uint8_t)p->v.modo;
    tm->armado = (uint8_t)p->armado;
    tm->en_posicion = (uint8_t)p->en_posicion;
    tm->orden = p->orden;
}

/* GPS crudo (con el desvío si lo falsean) y odometría visual de la cámara */
void piloto_sensores(const piloto_t *p, double t, msg_sensores_nav_t *s)
{
    memset(s, 0, sizeof *s);
    s->t = (float)t;
    s->gps_fix = !mundo->gps_inhibido;
    if (s->gps_fix) {
        double desvio = mundo->gps_falso && p->t >= mundo->t_falso ? mundo->desvio_ms * (p->t - mundo->t_falso) : 0;
        piloto_a_global(p, p->n, p->e + desvio, &s->gps_lat, &s->gps_lon);
    }
    s->vis_ok = mundo->visual_ok && p->v.alt_m > 5;
    if (s->vis_ok) piloto_a_global(p, p->n, p->e, &s->vis_lat, &s->vis_lon);
}

/* ---- en el PC: el piloto como pieza del bus ---- */
static void al_orden(const mensaje_t *m, void *ctx) { piloto_orden(ctx, &m->u.orden_vuelo); }

void piloto_conectar(piloto_t *p) { bus_suscribir(MSG_ORDEN_VUELO, al_orden, p); }

void piloto_avanzar(piloto_t *p, double t, double dt)
{
    piloto_paso(p, dt);
    p->t_ult_tm -= dt;
    if (p->t_ult_tm <= 0) {
        p->t_ult_tm = TELEMETRIA_S;
        mensaje_t m = { .tipo = MSG_TELEMETRIA };
        piloto_telemetria(p, t, &m.u.telemetria);
        bus_publicar(&m);
        mensaje_t s = { .tipo = MSG_SENSORES_NAV };
        piloto_sensores(p, t, &s.u.sensores);
        bus_publicar(&s);
    }
}
