/* vuelo.c: modelo de energía y avance del ala furtiva.
 * No es un simulador aerodinámico: usa las potencias de la ficha del diseño
 * (web/furtivo-ala.html) para saber si una misión cabe en la batería.
 * El vuelo real lo pilota PX4; en el hackathon, PX4 SITL. */
#include "piezas.h"
#include <string.h>

const perfil_t PERFIL_ALA_FURTIVA = {
    .p_estacionario_w = 4800,    /* 4 ventiladores, despegue y entrega          */
    .p_transicion_w   = 4000,    /* paso de ventiladores a ala                  */
    .p_crucero_w      = 1310,    /* a 120 km/h, con electrónica y Starlink      */
    .v_crucero_ms     = 33.3,
    .energia_util_wh  = 1887,    /* 85 % de 2 × 1.110 Wh                        */
    .reserva_wh       = 377,     /* 20 % de la útil                             */
};

/* tiempos fijos de una misión (s): despegue, transiciones, llegada y entrega, aterrizaje */
#define T_DESPEGUE    60.0
#define T_TRANSICION  15.0
#define T_LLEGADA     30.0
#define T_ENTREGA     40.0
#define T_ATERRIZAJE  60.0

void vuelo_iniciar(vuelo_t *v, const perfil_t *p, double viento_ms)
{
    memset(v, 0, sizeof *v);
    v->p = *p;
    v->energia_wh = p->energia_util_wh;
    v->viento_ms = viento_ms;
}

void vuelo_paso(vuelo_t *v, double dt)
{
    switch (v->modo) {
    case V_SUELO:        v->potencia_w = 15; break;
    case V_ESTACIONARIO: v->potencia_w = v->p.p_estacionario_w; break;
    case V_TRANSICION:   v->potencia_w = v->p.p_transicion_w; break;
    case V_CRUCERO:      v->potencia_w = v->p.p_crucero_w; break;
    }
    /* el avance horizontal lo calcula piloto.c, que sabe adónde va */
    /* sube o baja hacia la altura objetivo a 2 m/s */
    double d = v->alt_objetivo_m - v->alt_m, paso = 2.0 * dt;
    v->alt_m += d > paso ? paso : d < -paso ? -paso : d;
    v->energia_wh -= v->potencia_w * dt / 3600.0;
}

double vuelo_energia_necesaria(const perfil_t *p, double dist, double viento)
{
    double estacionario = (T_DESPEGUE + T_LLEGADA + T_ENTREGA + T_ATERRIZAJE) * p->p_estacionario_w;
    double transiciones = 4 * T_TRANSICION * p->p_transicion_w;
    double crucero = (dist / (p->v_crucero_ms - viento) + dist / (p->v_crucero_ms + viento)) * p->p_crucero_w;
    return (estacionario + transiciones + crucero) / 3600.0 + p->reserva_wh;
}
