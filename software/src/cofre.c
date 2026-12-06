/* cofre.c: el cabrestante que baja el cofre MARCH sin aterrizar, y el
 * registro de la carga.
 *
 *   - El dron se queda a 20 m y baja el cofre (2,3 kg) con un cable a
 *     0,5 m/s. Una célula de carga mide la tensión del cable.
 *   - Si la tensión se dispara, algo lo ha enganchado: para, sube 2 m y lo
 *     vuelve a intentar. Al segundo enganche corta el cable si el cofre está
 *     cerca del suelo (cae poco) y sigue.
 *   - Cuando la tensión cae a casi cero, el cofre está en el suelo: suelta el
 *     gancho y recoge el cable a 1 m/s.
 *   - Registra la temperatura del plasma liofilizado (se conserva entre 2 y
 *     25 °C) y los golpes. */
#include "piezas.h"
#include "bus.h"
#include "evento.h"
#include "mundo.h"
#include <math.h>
#include <string.h>

#define MASA_KG      2.3
#define G            9.81
#define V_BAJA       0.5
#define V_SUBE       1.0
#define ESPERA_S     3.0
#define TAU_TEMP_S   (3 * 3600.0)   /* cofre aislado */
#define PUBLICA_S    0.5

void cofre_iniciar(cofre_t *c)
{
    memset(c, 0, sizeof *c);
    c->temp = 18.0;                  /* sale del almacén de la base */
    c->t_pub = -1e9;
}

static void a_estado(cofre_t *c, uint8_t e, double t) { c->estado = e; c->t_estado = t; }

static void al_orden(const mensaje_t *msg, void *ctx)
{
    cofre_t *c = ctx;
    switch (msg->u.orden_cofre.accion) {
    case COFRE_BAJAR:  if (c->estado == CF_RECOGIDO && !c->entregado) { c->bajar = 1; } break;
    case COFRE_SUBIR:  c->bajar = 0; if (c->estado == CF_BAJANDO || c->estado == CF_ENGANCHADO) a_estado(c, CF_SUBIENDO, c->t); break;
    case COFRE_CORTAR: c->cortar = 1; break;
    }
}

static void al_telemetria(const mensaje_t *msg, void *ctx) { ((cofre_t *)ctx)->alt = msg->u.telemetria.alt_m; }

void cofre_conectar(cofre_t *c)
{
    bus_suscribir(MSG_ORDEN_COFRE, al_orden, c);
    bus_suscribir(MSG_TELEMETRIA, al_telemetria, c);
}

static void publicar(cofre_t *c, double t)
{
    mensaje_t m = { .tipo = MSG_COFRE };
    m.u.cofre.estado = c->estado;
    m.u.cofre.entregado = (uint8_t)c->entregado;
    m.u.cofre.alarma_temp = (uint8_t)(c->temp < 2 || c->temp > 25);
    m.u.cofre.cable_m = (float)c->cable;
    m.u.cofre.tension_n = (float)c->tension;
    m.u.cofre.temp_c = (float)c->temp;
    m.u.cofre.golpe_g = (float)c->golpe;
    bus_publicar(&m);
    c->t_pub = t;
}

static void cortar(cofre_t *c, double t)
{
    double caida = c->alt - c->cable;
    if (caida < 0) caida = 0;
    c->golpe = 1 + sqrt(2 * G * caida) / (G * 0.05);      /* frenado en 5 cm de espuma */
    c->entregado = 1;
    c->cable = 0;
    a_estado(c, CF_CORTADO, t);
    evento(t, "cofre", "Corta el cable: el cofre cae %.1f m (golpe de unos %.0f g, el material lo aguanta)", caida, c->golpe);
}

void cofre_paso(cofre_t *c, double t, double dt)
{
    c->t = t;
    uint8_t antes = c->estado;
    c->temp += (mundo->temp_ambiente - c->temp) * dt / TAU_TEMP_S;
    if (!c->alarma_avisada && (c->temp < 2 || c->temp > 25)) {
        c->alarma_avisada = 1;
        evento(t, "cofre", "El plasma está a %.1f °C, fuera de 2-25 °C: avisar al médico", c->temp);
    }
    if (c->cortar && c->estado != CF_CORTADO && c->estado != CF_RECOGIDO) { cortar(c, t); c->cortar = 0; }

    switch (c->estado) {
    case CF_RECOGIDO:
        c->tension = 0;
        if (c->bajar) { c->bajar = 0; a_estado(c, CF_BAJANDO, t); evento(t, "cofre", "Baja el cofre con el cabrestante desde %.0f m", c->alt); }
        break;
    case CF_BAJANDO:
        c->cable += V_BAJA * dt;
        c->tension = MASA_KG * G;
        if (mundo->enganche && c->enganches < 2 && c->cable > c->alt * 0.5 + c->enganches * 2) {
            c->enganches++;
            c->tension = 6 * MASA_KG * G;
            a_estado(c, CF_ENGANCHADO, t);
            evento(t, "cofre", "¡Tensión de %.0f N! Algo engancha el cable a %.1f m: para", c->tension, c->cable);
        } else if (c->cable >= c->alt - 0.1) {
            c->cable = c->alt;
            c->tension = 0.5;
            a_estado(c, CF_EN_SUELO, t);
        }
        break;
    case CF_ENGANCHADO:
        if (t - c->t_estado >= ESPERA_S) {
            if (c->enganches >= 2 && c->alt - c->cable < 8) cortar(c, t);
            else {
                c->cable -= 2;
                if (c->cable < 0) c->cable = 0;
                evento(t, "cofre", "Sube 2 m y lo vuelve a intentar");
                a_estado(c, CF_BAJANDO, t);
            }
        }
        break;
    case CF_EN_SUELO:
        if (t - c->t_estado >= 1.0) {
            c->entregado = 1;
            evento(t, "cofre", "Cofre en el suelo: la tensión cae a cero, suelta el gancho y recoge el cable");
            a_estado(c, CF_SUBIENDO, t);
        }
        break;
    case CF_SUBIENDO:
    case CF_CORTADO:
        c->tension = 0;
        c->cable -= V_SUBE * dt;
        if (c->cable <= 0) { c->cable = 0; a_estado(c, CF_RECOGIDO, t); }
        break;
    }
    if (c->estado != antes || t - c->t_pub >= PUBLICA_S) publicar(c, t);
}
