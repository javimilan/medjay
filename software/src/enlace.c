/* enlace.c: la radio del dron con el puesto de mando (malla Doodle Labs y
 * Starlink Mini) y lo que se sabe de la radio LoRa del aviso.
 *
 *   - Lo que sube del suelo (veto, confirmación del kit, revocación de un
 *     monitor, autorización para aflojar el torniquete) llega como MSG_SUBIDA.
 *     Con enlace se entrega al momento; si el enemigo inhibe la radio, se
 *     guarda en cola y se entrega en cuanto vuelve. Lo que lleva más de 10 min
 *     en cola se tira.
 *   - Sin enlace, el dron sigue con la misión cargada: no espera a nadie.
 *   - Cada 10 s en vuelo emite su identificación IFF para que la defensa
 *     aérea propia no lo derribe.
 *   - lora_tiempo_aire_ms(): fórmula de Semtech (AN1200.13). El aviso de 20
 *     bytes a SF7 y 125 kHz está 57 ms en el aire. */
#include "piezas.h"
#include "bus.h"
#include "evento.h"
#include "mundo.h"
#include <math.h>
#include <string.h>

#define CADUCA_S   600.0
#define IFF_S       10.0
#define CODIGO_IFF  0x4D4A

double lora_tiempo_aire_ms(int sf, double bw_khz, int cr, int carga, int preambulo, int crc, int cabecera_implicita)
{
    double tsim = pow(2, sf) / bw_khz;                          /* ms */
    int de = tsim > 16.0;                                       /* optimización para tasa baja */
    double num = 8.0 * carga - 4.0 * sf + 28 + 16 * crc - 20 * cabecera_implicita;
    double nsim = 8 + fmax(ceil(num / (4.0 * (sf - 2 * de))) * (cr + 4), 0);
    return (preambulo + 4.25) * tsim + nsim * tsim;
}

void enlace_iniciar(enlace_t *e)
{
    memset(e, 0, sizeof *e);
    e->ok = 1;
    e->t_pub = -1e9;
    e->t_iff = -1e9;
    e->lora_ms = lora_tiempo_aire_ms(7, 125, 1, 20, 8, 1, 0);
}

static void entregar(enlace_t *e, const msg_subida_t *s, double t)
{
    mensaje_t m;
    memset(&m, 0, sizeof m);
    m.tipo = (tipo_msg_t)s->tipo;
    switch (s->tipo) {
    case MSG_VETO:               m.u.veto.vetado = s->vetado; break;
    case MSG_KIT_CONFIRMADO:     break;
    case MSG_REVOCAR:            m.u.revocar.soldado = s->soldado; break;
    case MSG_AUTORIZA_DESINFLAR: m.u.autoriza.nonce = s->nonce; memcpy(m.u.autoriza.mac, s->mac, 8); break;
    default: return;
    }
    bus_publicar(&m);
    e->entregados++;
    (void)t;
}

static void publicar(enlace_t *e, double t)
{
    mensaje_t m = { .tipo = MSG_ENLACE };
    m.u.enlace.ok = (uint8_t)e->ok;
    m.u.enlace.en_cola = (uint16_t)e->ncola;
    m.u.enlace.caido_s = e->ok ? 0 : (float)(t - e->t_caida);
    m.u.enlace.lora_ms = (float)e->lora_ms;
    bus_publicar(&m);
    e->t_pub = t;
}

static void al_subida(const mensaje_t *msg, void *ctx)
{
    enlace_t *e = ctx;
    if (e->ok) { entregar(e, &msg->u.subida, e->t); return; }
    if (e->ncola == ENLACE_COLA) { memmove(e->cola, e->cola + 1, sizeof e->cola[0] * (ENLACE_COLA - 1)); e->ncola--; e->perdidos++; }
    e->cola[e->ncola].s = msg->u.subida;
    e->cola[e->ncola].t = e->t;
    e->ncola++;
}

static void al_estado(const mensaje_t *msg, void *ctx)
{
    enlace_t *e = ctx;
    int f = msg->u.estado.fase;
    e->volando = f >= F_DESPEGUE && f <= F_ATERRIZAJE;
}

static void al_telemetria(const mensaje_t *msg, void *ctx)
{
    enlace_t *e = ctx;
    e->lat = msg->u.telemetria.lat;
    e->lon = msg->u.telemetria.lon;
    e->alt = msg->u.telemetria.alt_m;
}

void enlace_conectar(enlace_t *e)
{
    bus_suscribir(MSG_SUBIDA, al_subida, e);
    bus_suscribir(MSG_ESTADO_MISION, al_estado, e);
    bus_suscribir(MSG_TELEMETRIA, al_telemetria, e);
}

void enlace_paso(enlace_t *e, double t)
{
    e->t = t;
    int ok = !mundo->radio_inhibida;
    if (ok != e->ok) {
        e->ok = ok;
        if (!ok) {
            e->t_caida = t;
            evento(t, "radio", "Enlace perdido: inhiben la radio. El dron sigue con la misión cargada");
        } else
            evento(t, "radio", "Enlace recuperado tras %.0f s: entrega %d órdenes que esperaban", t - e->t_caida, e->ncola);
        publicar(e, t);
    }
    if (e->ok && e->ncola) {
        for (int i = 0; i < e->ncola; i++)
            if (t - e->cola[i].t <= CADUCA_S) entregar(e, &e->cola[i].s, t);
            else e->perdidos++;
        e->ncola = 0;
    }
    if (t - e->t_pub >= 1.0) publicar(e, t);
    if (e->volando && t - e->t_iff >= IFF_S) {
        e->t_iff = t;
        mensaje_t m = { .tipo = MSG_IFF };
        m.u.iff.codigo = CODIGO_IFF;
        m.u.iff.lat = e->lat; m.u.iff.lon = e->lon; m.u.iff.alt_m = (float)e->alt;
        bus_publicar(&m);
    }
}
