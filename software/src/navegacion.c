/* navegacion.c: saber dónde está el dron aunque el enemigo inhiba o falsee el GPS.
 *
 * Compara el GPS que da la Pixhawk con la odometría visual de la cámara:
 *   - Si no cuadran durante 3 s (más de 40 m), el GPS está suplantado: deja
 *     de fiarse de él para toda la misión y pasa a navegación visual.
 *   - Sin GPS (inhibido) pero con cámara: visual.
 *   - Sin GPS ni cámara (de noche y con inhibición): inercial, a estima; la
 *     incertidumbre crece con lo recorrido y la misión decide si vuelve.
 * Cada cambio de fuente se le dice a la Pixhawk (ORD_FUENTE_NAV, que en
 * MAVLink es un COMMAND_LONG), como se haría con los parámetros de EKF2. */
#include "piezas.h"
#include "bus.h"
#include "evento.h"
#include <math.h>
#include <string.h>

#define UMBRAL_M      40.0
#define CONFIRMA_S     3.0
#define PUBLICA_S      1.0

static const char *const NOMBRE[] = { "GPS", "visual", "inercial" };

void navegacion_iniciar(navegacion_t *n)
{
    memset(n, 0, sizeof *n);
    n->fuente = NAV_GPS;
    n->t_disc = -1;
    n->incert = 5;
    n->t_pub = -1e9;
}

static void publicar(navegacion_t *n, double t)
{
    mensaje_t m = { .tipo = MSG_NAVEGACION };
    m.u.navegacion.t = (float)t;
    m.u.navegacion.fuente = n->fuente;
    m.u.navegacion.gps_sospechoso = (uint8_t)n->sospechoso;
    m.u.navegacion.incertidumbre_m = (float)n->incert;
    m.u.navegacion.discrepancia_m = (float)n->disc;
    bus_publicar(&m);
    n->t_pub = t;
}

static void al_sensores(const mensaje_t *msg, void *ctx)
{
    navegacion_t *n = ctx;
    const msg_sensores_nav_t *s = &msg->u.sensores;
    double t = s->t;
    n->disc = s->gps_fix && s->vis_ok ? distancia_m(s->gps_lat, s->gps_lon, s->vis_lat, s->vis_lon) : 0;

    if (s->gps_fix && s->vis_ok && n->disc > UMBRAL_M) {
        if (n->t_disc < 0) n->t_disc = t;
        if (!n->sospechoso && t - n->t_disc >= CONFIRMA_S) {
            n->sospechoso = 1;
            evento(t, "navegacion", "El GPS y la cámara no cuadran (%.0f m durante %.0f s): GPS suplantado. Ya no se fía de él",
                   n->disc, CONFIRMA_S);
        }
    } else n->t_disc = -1;

    uint8_t nueva = s->vis_ok && (n->sospechoso || !s->gps_fix) ? NAV_VISUAL
                  : s->gps_fix && !n->sospechoso ? NAV_GPS : NAV_INERCIAL;
    if (nueva == NAV_INERCIAL && n->alt < 5) nueva = n->fuente;     /* en tierra la cámara no ve: no cambia nada */
    if (nueva != n->fuente) {
        if (nueva == NAV_INERCIAL) n->dist_ins = 0;
        evento(t, "navegacion", "Navegación: pasa de %s a %s%s", NOMBRE[n->fuente], NOMBRE[nueva],
               nueva == NAV_INERCIAL ? " (sin GPS ni cámara: a estima)" : "");
        n->fuente = nueva;
        mensaje_t o = { .tipo = MSG_ORDEN_VUELO };
        o.u.orden_vuelo.orden = ORD_FUENTE_NAV;
        o.u.orden_vuelo.fuente = nueva;
        bus_publicar(&o);
        publicar(n, t);
    }
    n->incert = n->fuente == NAV_GPS ? 5 : n->fuente == NAV_VISUAL ? 10 : 10 + 0.02 * n->dist_ins;
    if (t - n->t_pub >= PUBLICA_S) publicar(n, t);
}

static void al_telemetria(const mensaje_t *msg, void *ctx)
{
    navegacion_t *n = ctx;
    const msg_telemetria_t *tm = &msg->u.telemetria;
    if (n->t_tel > 0 && n->fuente == NAV_INERCIAL) n->dist_ins += tm->vel_ms * (tm->t - n->t_tel);
    n->t_tel = tm->t;
    n->alt = tm->alt_m;
}

void navegacion_conectar(navegacion_t *n)
{
    bus_suscribir(MSG_SENSORES_NAV, al_sensores, n);
    bus_suscribir(MSG_TELEMETRIA, al_telemetria, n);
}
