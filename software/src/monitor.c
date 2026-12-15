/* monitor.c: el monitor de muñeca del soldado (simulado).
 *
 *   - Mide pulso, oxígeno, tensión, respiración, temperatura y movimiento, y
 *     combina las señales: el pulsioxímetro engaña con frío, shock o
 *     movimiento, así que entonces no se fía solo de él.
 *   - Si ve algo grave, vibra 15 s para que el soldado pueda cancelar una
 *     falsa alarma. Si no la cancela, manda una sola ráfaga: el aviso firmado
 *     de 20 bytes. Mientras todo va bien, calla.
 *   - Baliza UWB: solo contesta al reto del dron cuando lo tiene encima
 *     (menos de 100 m) y firma cada respuesta con el reto, que cambia cada vez.
 * Las curvas son simplificadas (orden de magnitud correcto, no un modelo
 * fisiológico): Marc debe revisarlas y afinarlas. */
#include "piezas.h"
#include "bus.h"
#include "claves.h"
#include "evento.h"
#include "mundo.h"
#include <math.h>
#include <string.h>

#define VIBRA_S     15.0f
#define ALCANCE_UWB 100.0

static float lim(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

/* ruido determinista pequeño para que no parezcan rectas */
static float ruido(float t, float amp) { return amp * (float)(sin(t * 1.7) * 0.6 + sin(t * 0.37 + 1.3) * 0.4); }

void monitor_iniciar(monitor_t *m, escenario_t e, uint16_t id, double lat, double lon, const uint8_t *clave)
{
    memset(m, 0, sizeof *m);
    m->escenario = e; m->id = id; m->lat = lat; m->lon = lon; m->clave = clave;
    m->t_herida = 10.0f;
    m->t_torniquete = -1.0f;
    m->t_critico = -1.0f;
    m->contador = 1000;
}

int constantes_criticas(const msg_constantes_t *c, uint8_t *motivo)
{
    if (c->spo2_fiable && c->spo2 < 90.0f) { if (motivo) *motivo = MOTIVO_RESPIRATORIO; return 1; }
    if (c->pas < 80.0f || c->irc < 0.25f) { if (motivo) *motivo = MOTIVO_SHOCK; return 1; }
    if (c->irc < 0.4f || (c->fc > 120.0f && c->pas < 90.0f)) { if (motivo) *motivo = MOTIVO_HEMORRAGIA; return 1; }
    /* SpO2 baja pero no fiable: solo si la respiración también lo dice */
    if (!c->spo2_fiable && c->spo2 < 88.0f && c->fr > 30.0f) { if (motivo) *motivo = MOTIVO_RESPIRATORIO; return 1; }
    return 0;
}

static void calcula(monitor_t *m, float t, msg_constantes_t *c)
{
    float p = lim((t - m->t_herida) / 240.0f, 0, 1);       /* deterioro en 4 min */
    if (m->t_torniquete >= 0) {                              /* deja de sangrar: mejora poco a poco */
        p = m->p_congelado - 0.3f * lim((t - m->t_torniquete) / 600.0f, 0, 1);
        if (p < 0) p = 0;
    }
    memset(c, 0, sizeof *c);
    c->t = t;
    c->movimiento = 0.1f;
    switch (m->escenario) {
    case ESC_HEMORRAGIA:
        c->fc = 80 + 62 * p; c->pas = 122 - 44 * p; c->spo2 = 97 - 3 * p; c->fr = 16 + 10 * p; c->irc = 1 - 0.82f * p; break;
    case ESC_NEUMOTORAX:
        c->fc = 80 + 45 * p; c->pas = 120 - 20 * p; c->spo2 = 97 - 13 * p; c->fr = 16 + 18 * p; c->irc = 1 - 0.4f * p; break;
    case ESC_SHOCK:
        c->fc = 80 + 65 * p; c->pas = 120 - 50 * p; c->spo2 = 97 - 5 * p; c->fr = 16 + 14 * p; c->irc = 1 - 0.9f * p; break;
    case ESC_FALSA_ALARMA: {                                 /* esfuerzo: pulso alto, tensión normal, mucho movimiento */
        float b = (float)fmax(0, sin(lim((t - m->t_herida) / 120.0f, 0, 1) * 3.14159));
        c->fc = 80 + 65 * b; c->pas = 124 + 12 * b; c->spo2 = 97 - 9 * b; c->fr = 16 + 14 * b; c->irc = 0.92f - 0.1f * b;
        c->movimiento = 0.2f + 0.7f * b; break; }
    }
    /* la piel se enfría con el shock y con el frío de fuera */
    c->temp = 36.4f - 3.0f * (1 - c->irc) - (mundo->temp_ambiente < 5 ? 0.3f : 0.0f);
    c->fc += ruido(t, 2.0f); c->pas += ruido(t + 5, 1.5f); c->spo2 = lim(c->spo2 + ruido(t + 9, 0.4f), 60, 100);
    c->irc = lim(c->irc + ruido(t + 2, 0.01f), 0, 1);
    c->spo2_fiable = c->temp >= 34.0f && c->pas >= 75.0f && c->movimiento < 0.5f;
    c->torniquete_puesto = m->t_torniquete >= 0;
}

void monitor_paso(monitor_t *m, float t)
{
    if (t < m->proximo_envio) return;
    m->proximo_envio = t + 1.0f;                             /* constantes cada segundo (al dron, no por radio) */
    msg_constantes_t c; calcula(m, t, &c);
    m->ultimo = c;
    mensaje_t mc = { .tipo = MSG_CONSTANTES }; mc.u.constantes = c; bus_publicar(&mc);

    uint8_t motivo = 0;
    if (m->avisos_enviados || m->cancelado) return;
    if (!constantes_criticas(&c, &motivo)) { m->t_critico = -1; return; }
    if (m->t_critico < 0) { m->t_critico = t; m->vibrando = 1; return; }      /* vibra: el soldado puede cancelar */
    if (mundo->soldado_cancela) {
        m->cancelado = 1; m->vibrando = 0;
        evento(t, "monitor", "The soldier cancels the alert during the vibration: nothing goes out by radio");
        return;
    }
    if (t - m->t_critico < VIBRA_S) return;
    m->vibrando = 0;
    mensaje_t ma = { .tipo = MSG_AVISO };
    uint8_t grav = (uint8_t)lim(255 * (1 - c.irc), 0, 255);
    aviso_construir(ma.u.aviso.trama, m->clave, m->id, ++m->contador, m->lat, m->lon, grav, motivo);
    bus_publicar(&ma);
    m->avisos_enviados++;
}

static void al_torniquete(const mensaje_t *msg, void *ctx)
{
    monitor_t *m = ctx;
    if (msg->u.orden.inflar && m->t_torniquete < 0 && m->escenario == ESC_HEMORRAGIA) {
        m->t_torniquete = m->ultimo.t;
        m->p_congelado = lim((m->ultimo.t - m->t_herida) / 240.0f, 0, 1);
    }
}

/* la baliza UWB: contesta al reto del dron si lo tiene cerca */
static void al_reto(const mensaje_t *msg, void *ctx)
{
    monitor_t *m = ctx;
    if (!mundo->baliza_ok) return;
    double dn = (m->lat - mundo->dron_lat) * 111195.0;
    double de = (m->lon - mundo->dron_lon) * 111195.0 * cos(mundo->dron_lat * 3.14159265358979 / 180.0);
    if (sqrt(dn * dn + de * de + (double)mundo->dron_alt * mundo->dron_alt) > ALCANCE_UWB) return;
    mensaje_t r = { .tipo = MSG_BALIZA_RESPUESTA };
    r.u.baliza.soldado = m->id;
    r.u.baliza.nonce = msg->u.reto.nonce;
    firma8(m->clave, "UWB", msg->u.reto.nonce, m->id, r.u.baliza.mac);
    r.u.baliza.dn = (float)dn;
    r.u.baliza.de = (float)de;
    bus_publicar(&r);
}

void monitor_conectar(monitor_t *m)
{
    bus_suscribir(MSG_ORDEN_TORNIQUETE, al_torniquete, m);
    bus_suscribir(MSG_BALIZA_RETO, al_reto, m);
}
