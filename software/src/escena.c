/* escena.c: los de fuera y el mundo, según el caso (ver escena.h).
 *
 *   puesto de mando  veta a los 12 s de cuenta atrás si el caso lo pide;
 *                    revoca el monitor si es un cebo (con el dron en el aire)
 *   médico           confirma el kit por radio 12 s después de verlo
 *   compañero        contesta dónde está la herida; pone el manguito del
 *                    compartimento M2 60 s después de tener el cofre
 *   enemigo          graba el aviso y lo repite; inhibe la radio; falsea o
 *                    inhibe el GPS en pleno crucero
 *   defensa aérea    ve la identificación IFF del dron y no dispara
 * Todo lo que va del suelo al dron por radio sale como MSG_SUBIDA, y la
 * radio del dron decide si llega. */
#include "escena.h"
#include "bus.h"
#include "claves.h"
#include "evento.h"
#include "mundo.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define M_POR_GRADO 111195.0

static void decir(escena_t *e, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void decir(escena_t *e, const char *fmt, ...)
{
    char txt[120];
    va_list ap; va_start(ap, fmt); vsnprintf(txt, sizeof txt, fmt, ap); va_end(ap);
    evento(e->t, "escena", "%s", txt);
    if (e->ops.dice) e->ops.dice(e->ops.ctx, e->t, txt);
}

static void subir(uint8_t tipo, const char *quien, uint16_t soldado, uint8_t vetado)
{
    mensaje_t m = { .tipo = MSG_SUBIDA };
    m.u.subida.tipo = tipo;
    m.u.subida.soldado = soldado;
    m.u.subida.vetado = vetado;
    snprintf(m.u.subida.quien, sizeof m.u.subida.quien, "%s", quien);
    bus_publicar(&m);
}

void escena_iniciar(escena_t *e, const caso_t *c, escena_ops_t ops, double base_lat, double base_lon)
{
    memset(e, 0, sizeof *e);
    e->c = c;
    e->ops = ops;
    e->fase = -1;
    e->t_aviso = e->t_cofre = e->t_pregunta = e->t_manguito = e->t_crucero = -1;
    /* el mundo de este caso */
    mundo->herido_lat = base_lat + c->km * 1000 / M_POR_GRADO;
    mundo->herido_lon = base_lon;
    mundo->baliza_ok = !c->sin_baliza;
    mundo->otra_persona = c->otra_persona;                     /* otra persona caliente a 15 m al este */
    mundo->otra_lat = mundo->herido_lat;
    mundo->otra_lon = base_lon + 15.0 / (M_POR_GRADO * 0.66);
    mundo->enganche = c->enganche;
    mundo->suelo_herido = -c->zanja_m;
    mundo->lidar_roto = c->sin_lidar;
    mundo->nobst = 0;
    if (c->arbol) {                                        /* copa de 5 m de radio y 12 m de alto, 1 m al sur del herido */
        mundo->obst[0].lat = mundo->herido_lat - 1.0 / M_POR_GRADO;
        mundo->obst[0].lon = mundo->herido_lon;
        mundo->obst[0].radio = 5;
        mundo->obst[0].altura = 12;
        mundo->nobst = 1;
    }
    mundo->soldado_cancela = c->cancela;
    mundo->visual_ok = !c->de_noche;
}

static void al_estado(const mensaje_t *m, void *ctx)
{
    escena_t *e = ctx;
    if (m->u.estado.fase == e->fase) return;
    e->fase = m->u.estado.fase;
    e->t_fase = e->t;
    if (e->fase == F_CRUCERO_IDA && e->t_crucero < 0) e->t_crucero = e->t;
}

static void al_kit(const mensaje_t *m, void *ctx) { escena_t *e = ctx; e->kit = m->u.kit; e->hay_kit = 1; }
static void al_cofre(const mensaje_t *m, void *ctx) { escena_t *e = ctx; (void)m; if (e->t_cofre < 0) e->t_cofre = e->t; }
static void al_pregunta(const mensaje_t *m, void *ctx) { escena_t *e = ctx; (void)m; if (e->t_pregunta < 0) e->t_pregunta = e->t; }
static void al_aviso_valido(const mensaje_t *m, void *ctx) { escena_t *e = ctx; (void)m; if (e->t_aviso < 0) e->t_aviso = e->t; }

static void al_aviso(const mensaje_t *m, void *ctx)
{
    escena_t *e = ctx;
    if (e->enemigo_grabo) return;
    memcpy(e->grabada, m->u.aviso.trama, AVISO_BYTES);
    e->enemigo_grabo = 1;
    if (e->c->repetir) decir(e, "Enemy: records the radio burst of the alert (20 bytes, 57 ms)");
}

static void al_iff(const mensaje_t *m, void *ctx)
{
    escena_t *e = ctx;
    if (e->iff_visto) return;
    e->iff_visto = 1;
    decir(e, "Friendly air defence: identifies the drone by IFF (code %04X) and holds fire", m->u.iff.codigo);
}

void escena_conectar(escena_t *e)
{
    bus_suscribir(MSG_ESTADO_MISION, al_estado, e);
    bus_suscribir(MSG_KIT_PROPUESTO, al_kit, e);
    bus_suscribir(MSG_COFRE_EN_SUELO, al_cofre, e);
    bus_suscribir(MSG_PREGUNTA, al_pregunta, e);
    bus_suscribir(MSG_AVISO, al_aviso, e);
    bus_suscribir(MSG_AVISO_VALIDO, al_aviso_valido, e);
    bus_suscribir(MSG_IFF, al_iff, e);
}

static int tiene(const msg_kit_t *k, const char *c)
{
    for (int i = 0; i < k->n; i++) if (!strcmp(k->comp[i], c)) return 1;
    return 0;
}

void escena_paso(escena_t *e, double t, double t_tq)
{
    const caso_t *c = e->c;
    e->t = t;

    /* ---- el enemigo y el mundo ---- */
    if (e->t_aviso >= 0 && (c->radio_desde || c->radio_hasta)) {
        int inhibida = t >= e->t_aviso + c->radio_desde && t < e->t_aviso + c->radio_hasta;
        if (inhibida != mundo->radio_inhibida) {
            mundo->radio_inhibida = (uint8_t)inhibida;
            decir(e, inhibida ? "Enemy: jams the radio" : "Enemy: stops jamming the radio");
        }
    }
    if (e->t_crucero >= 0 && t - e->t_crucero > 60 && c->gps && !mundo->gps_inhibido && !mundo->gps_falso) {
        if (c->gps == 1) { mundo->gps_inhibido = 1; decir(e, "Enemy: jams the GPS%s", c->de_noche ? " (and it is night: the camera is blind)" : ""); }
        else { mundo->gps_falso = 1; mundo->desvio_ms = 3; mundo->t_falso = t; decir(e, "Enemy: spoofs the GPS; the position drifts 3 m/s to the east"); }
    }
    if (c->repetir && e->enemigo_grabo && !e->repetida && t > 70) {
        mensaje_t a = { .tipo = MSG_AVISO };
        memcpy(a.u.aviso.trama, e->grabada, AVISO_BYTES);
        bus_publicar(&a);
        decir(e, "Enemy: replays the recorded alert over the radio");
        e->repetida = 1;
    }

    /* ---- puesto de mando ---- */
    if (!e->manual && c->vetar && !e->vetado && e->fase == F_VETO && t - e->t_fase > 12) {
        subir(MSG_VETO, "mando", 0, 1);
        decir(e, "Command post: VETOES the take-off");
        e->vetado = 1;
    }
    if (!e->manual && c->cebo && !e->revocado && e->t_crucero >= 0 && t - e->t_crucero > 120) {
        subir(MSG_REVOCAR, "mando", 17, 0);
        decir(e, "Command post: soldier 17's monitor is in enemy hands. Revokes it");
        e->revocado = 1;
    }

    /* ---- matar un proceso en pleno vuelo (la demo del supervisor) ---- */
    if (c->matar && !e->matado && e->t_crucero >= 0 && t - e->t_crucero > 120) {
        e->matado = 1;
        /* el nombre interno no cambia; en pantalla va en inglés */
        const char *visto = !strcmp(c->matar, "ia") ? "ai" : !strcmp(c->matar, "vuelo") ? "flight"
                          : !strcmp(c->matar, "torniquete") ? "tourniquet" : !strcmp(c->matar, "navegacion") ? "navigation" : c->matar;
        decir(e, "The '%s' process is killed mid-flight", visto);
        if (e->ops.matar) e->ops.matar(e->ops.ctx, c->matar);
    }

    /* ---- en el suelo: compañero y herido ---- */
    if (e->t_pregunta >= 0 && !e->respondido && t - e->t_pregunta > 5) {
        e->respondido = 1;
        mensaje_t r = { .tipo = MSG_RESPUESTA };
        r.u.respuesta.zona = c->zona;
        r.u.respuesta.quien = 2;
        bus_publicar(&r);
        static const char *const ZONA[] = { "I don't know", "in the leg", "in the arm", "in the groin", "in the torso" };
        decir(e, "Buddy, to the speaker: '%s'", c->zona < 5 ? ZONA[c->zona] : "?");
    }

    /* ---- médico de la base ---- */
    if (!e->manual && !c->sin_medico && !e->confirmado && e->fase == F_CONFIRMACION && t - e->t_fase > 12) {
        subir(MSG_KIT_CONFIRMADO, "medico", 0, 0);
        decir(e, "Base medic: confirms the kit");
        e->confirmado = 1;
    }

    /* ---- el compañero pone el manguito del M2 ---- */
    if (e->t_cofre >= 0 && e->t_manguito < 0 && t - e->t_cofre > 60 && e->hay_kit && tiene(&e->kit, "M2")) {
        mensaje_t o = { .tipo = MSG_ORDEN_TORNIQUETE };
        o.u.orden.inflar = 1;
        o.u.orden.objetivo_mmhg = 229;
        bus_publicar(&o);
        e->t_manguito = t;
        e->t_manguito_tq = t_tq;
        decir(e, "Buddy: puts the cuff from compartment M2 on the thigh; it inflates itself to 229 mmHg");
    }
    if (c->incidencias_tq && e->t_manguito >= 0) {
        double tr = t_tq - e->t_manguito_tq;
        if (e->ev_tq == 0 && tr > e->ops.t_incidencias[0]) {
            if (e->ops.fuga) e->ops.fuga(e->ops.ctx, 0.02);
            decir(e, "Puncture in the cuff: the leak is 10 times bigger");
            e->ev_tq++;
        } else if (e->ev_tq == 1 && tr > e->ops.t_incidencias[1]) {
            if (e->ops.resbala) e->ops.resbala(e->ops.ctx, 50, 205);
            decir(e, "The cuff slips: drops 50 mmHg at once");
            e->ev_tq++;
        } else if (e->ev_tq == 2 && tr > e->ops.t_incidencias[2]) {
            decir(e, "The tourniquet control process hangs");
            if (e->ops.matar) e->ops.matar(e->ops.ctx, "torniquete");
            e->ev_tq++;
        }
    }
}

int escena_terminada(const escena_t *e, double t, double t_tq, double tiempo_torniquete)
{
    int fin = e->fase == F_FIN || e->fase == F_VETADA || e->fase == F_RECHAZADA;
    if (fin && (e->t_manguito < 0 || t_tq - e->t_manguito_tq > tiempo_torniquete)) return 1;
    if (e->fase <= F_ESPERA && t > 900) return 1;           /* nadie avisó */
    return 0;
}
