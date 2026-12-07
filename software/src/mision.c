/* mision.c: la máquina de estados que decide qué hace el dron.
 *
 * Aviso válido -> ¿cabe en la batería? -> cuenta atrás de veto -> despegue ->
 * crucero -> llegada: térmica y baliza UWB localizan al herido y el dron se
 * recoloca encima -> la IA propone el kit y espera confirmación (o actúa) ->
 * baja el cofre con el cabrestante sin aterrizar -> vuelve -> aterriza.
 *
 * Por el camino puede abortar y volver:
 *   - si la energía no da para volver;
 *   - si navega a estima (sin GPS ni cámara) y ya no sabe bien dónde está;
 *   - si el mando revoca el monitor que avisó (posible cebo).
 * Sin enlace con el mando sigue con la misión cargada: no espera a nadie.
 * La misión no toca el hardware: manda órdenes a la Pixhawk, al buscador y
 * al cofre, y cada evento sale al bus para la caja negra y la estación. */
#include "piezas.h"
#include "bus.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define VETO_S          30.0
#define ALT_CRUCERO    120.0
#define ALT_ENTREGA     20.0
#define T_TRANSICION    15.0
#define T_ATERRIZAJE    60.0
#define BUSQUEDA_MAX   150.0
#define CONFIRMA_MAX    90.0
#define ENTREGA_MAX    240.0
#define INCERT_MAX     300.0     /* m: a estima, si no sabe dónde está, vuelve */
#define RECOLOCA_MIN     3.0     /* m: por debajo de esto no se recoloca       */
#define HUECO_MAX       15.0     /* s: si el LiDAR no contesta, baja donde está */

const char *NOMBRE_FASE[F__TOTAL] = {
    "espera", "cuenta atrás de veto", "despegue", "transición a ala", "crucero de ida", "llegada y búsqueda del herido",
    "espera confirmación del kit", "bajada del cofre", "transición a ala", "crucero de vuelta", "aterrizaje",
    "fin", "vetada", "rechazada"
};

const char *NOMBRE_RESULTADO[RES__TOTAL] = {
    "en curso", "entregado", "vetada", "rechazada", "abortada (energía)", "abortada (navegación)",
    "abortada (monitor revocado)", "humanitario", "no encontrado", "no entregado"
};

double distancia_m(double la1, double lo1, double la2, double lo2)
{
    const double R = 6371000.0, r = 3.14159265358979 / 180.0;
    double dla = (la2 - la1) * r, dlo = (lo2 - lo1) * r;
    double a = sin(dla / 2) * sin(dla / 2) + cos(la1 * r) * cos(la2 * r) * sin(dlo / 2) * sin(dlo / 2);
    return 2 * R * asin(sqrt(a));
}

void mision_evento(mision_t *m, double t, const char *fmt, ...)
{
    char txt[120];
    va_list ap; va_start(ap, fmt);
    vsnprintf(txt, sizeof txt, fmt, ap);
    va_end(ap);
    if (m->nev < EVENTOS_MAX) { m->ev[m->nev].t = t; memcpy(m->ev[m->nev].txt, txt, sizeof txt); m->nev++; }
    mensaje_t e = { .tipo = MSG_EVENTO };
    e.u.evento.t = (float)t;
    strcpy(e.u.evento.pieza, "mision");
    snprintf(e.u.evento.texto, sizeof e.u.evento.texto, "%.99s", txt);
    bus_publicar(&e);
}

static void ordenar(uint8_t orden, double lat, double lon, float alt)
{
    mensaje_t o = { .tipo = MSG_ORDEN_VUELO };
    o.u.orden_vuelo.orden = orden;
    o.u.orden_vuelo.lat = lat;
    o.u.orden_vuelo.lon = lon;
    o.u.orden_vuelo.alt_m = alt;
    bus_publicar(&o);
}

static void buscar(const mision_t *m, int activar)
{
    mensaje_t b = { .tipo = MSG_BUSQUEDA };
    b.u.busqueda.activar = (uint8_t)activar;
    b.u.busqueda.soldado = m->aviso.soldado;
    b.u.busqueda.lat = m->aviso.lat;
    b.u.busqueda.lon = m->aviso.lon;
    bus_publicar(&b);
}

static void a_fase(mision_t *m, fase_t f, double t)
{
    m->fase = f; m->t_fase = t;
    switch (f) {
    case F_VETO:               ordenar(ORD_ARMAR, 0, 0, 0); break;
    case F_DESPEGUE:           ordenar(ORD_DESPEGAR, 0, 0, ALT_CRUCERO); break;
    case F_TRANSICION_IDA:     ordenar(ORD_TRANSICION_ALA, 0, 0, ALT_CRUCERO); break;
    case F_CRUCERO_IDA:        ordenar(ORD_IR_A, m->aviso.lat, m->aviso.lon, ALT_CRUCERO); break;
    case F_LLEGADA:            ordenar(ORD_ESTACIONARIO, 0, 0, ALT_ENTREGA); buscar(m, 1); break;
    case F_TRANSICION_VUELTA:  ordenar(ORD_TRANSICION_ALA, 0, 0, ALT_CRUCERO); buscar(m, 0); break;
    case F_CRUCERO_VUELTA:     ordenar(ORD_IR_A, m->base_lat, m->base_lon, ALT_CRUCERO); break;
    case F_ATERRIZAJE:         ordenar(ORD_ATERRIZAR, 0, 0, 0); break;
    case F_FIN:
        ordenar(ORD_DESARMAR, 0, 0, 0);
        m->energia_aterrizaje_wh = m->tel.energia_wh;
        if (m->resultado == RES_EN_CURSO) m->resultado = RES_ENTREGADO;
        break;
    default: break;
    }
    mision_evento(m, t, "Fase: %s", NOMBRE_FASE[f]);
}

/* vuelve a casa desde donde esté */
static void abortar(mision_t *m, double t, resultado_t r, const char *por_que)
{
    m->resultado = r;
    mision_evento(m, t, "%s: vuelve a la base", por_que);
    a_fase(m, F_TRANSICION_VUELTA, t);
}

/* ¿la Pixhawk ha cumplido esta orden? (la telemetría dice cuál fue la última) */
static int cumplida(const mision_t *m, uint8_t orden) { return m->hay_tel && m->tel.orden == orden && m->tel.en_posicion; }

double mision_distancia_base(const mision_t *m)
{
    return m->hay_tel ? distancia_m(m->base_lat, m->base_lon, m->tel.lat, m->tel.lon) : 0;
}

/* ---------- lo que llega por el bus ---------- */
static void al_telemetria(const mensaje_t *msg, void *ctx) { mision_t *m = ctx; m->tel = msg->u.telemetria; m->hay_tel = 1; }
static void al_constantes(const mensaje_t *msg, void *ctx) { ((mision_t *)ctx)->ultimas = msg->u.constantes; }
static void al_navegacion(const mensaje_t *msg, void *ctx) { ((mision_t *)ctx)->nav = msg->u.navegacion; }
static void al_cofre(const mensaje_t *msg, void *ctx) { ((mision_t *)ctx)->cofre = msg->u.cofre; }
static void al_lidar(const mensaje_t *msg, void *ctx) { ((mision_t *)ctx)->lidar = msg->u.lidar; }

static void al_kit(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    if (m->fase > F_CONFIRMACION) return;                    /* el cofre ya baja con lo que se decidió */
    m->kit = msg->u.kit;
    m->kit_listo = 1;
}

static void al_aviso(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    if (m->fase != F_ESPERA) return;
    m->aviso = msg->u.aviso_valido;
    m->distancia_m = distancia_m(m->base_lat, m->base_lon, m->aviso.lat, m->aviso.lon);
    double t = m->t;
    m->t_aviso = t;
    mision_evento(m, t, "Aviso válido del soldado %u (gravedad %u/255) a %.1f km", m->aviso.soldado, m->aviso.gravedad, m->distancia_m / 1000);
    double necesita = vuelo_energia_necesaria(&m->perfil, m->distancia_m, m->viento_ms);
    if (necesita > m->perfil.energia_util_wh || m->viento_ms >= m->perfil.v_crucero_ms * 0.6) {
        mision_evento(m, t, "Misión rechazada: necesita %.0f Wh con reserva y hay %.0f Wh. Avisar a evacuación terrestre", necesita, m->perfil.energia_util_wh);
        m->resultado = RES_RECHAZADA;
        a_fase(m, F_RECHAZADA, t);
        return;
    }
    mision_evento(m, t, "Cabe en la batería: necesita %.0f de %.0f Wh (incluye %.0f de reserva)", necesita, m->perfil.energia_util_wh, m->perfil.reserva_wh);
    a_fase(m, F_VETO, t);
}

static void al_veto(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    if (m->fase == F_VETO && msg->u.veto.vetado) {
        mision_evento(m, m->t, "El puesto de mando veta el despegue");
        m->resultado = RES_VETADA;
        a_fase(m, F_VETADA, m->t);
    }
}

static void al_confirmado(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx; (void)msg;
    if (m->fase == F_CONFIRMACION && !m->kit_confirmado) { m->kit_confirmado = 1; snprintf(m->confirmado_por, sizeof m->confirmado_por, "%s", "el médico (por radio)"); }
}

static void al_respuesta(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    if (m->fase == F_CONFIRMACION && msg->u.respuesta.confirma_kit && !m->kit_confirmado) {
        m->kit_confirmado = 1;
        snprintf(m->confirmado_por, sizeof m->confirmado_por, "%s", msg->u.respuesta.quien == 1 ? "el herido" : "el compañero");
    }
}

static void al_revocar(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    if (msg->u.revocar.soldado != m->aviso.soldado || m->fase == F_ESPERA) return;
    if (m->fase == F_VETO) { m->resultado = RES_REVOCADA; mision_evento(m, m->t, "El mando revoca el monitor que avisó"); a_fase(m, F_VETADA, m->t); }
    else if (m->fase >= F_DESPEGUE && m->fase <= F_CONFIRMACION)
        abortar(m, m->t, RES_REVOCADA, "El mando revoca el monitor que avisó (posible cebo)");
}

static void al_localizado(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    if (m->fase != F_LLEGADA || m->localizado) return;
    m->loc = msg->u.localizado;
    m->localizado = 1;
}

static void al_enlace(const mensaje_t *msg, void *ctx)
{
    mision_t *m = ctx;
    int ok = msg->u.enlace.ok;
    if (ok == m->enlace_ok) return;
    m->enlace_ok = ok;
    if (!ok) m->t_sin_enlace = m->t;
}

void mision_iniciar(mision_t *m, double base_lat, double base_lon, double viento_ms)
{
    memset(m, 0, sizeof *m);
    m->base_lat = base_lat; m->base_lon = base_lon; m->viento_ms = viento_ms;
    m->perfil = PERFIL_ALA_FURTIVA;
    m->enlace_ok = 1;
}

void mision_conectar(mision_t *m)
{
    bus_suscribir(MSG_AVISO_VALIDO, al_aviso, m);
    bus_suscribir(MSG_VETO, al_veto, m);
    bus_suscribir(MSG_CONSTANTES, al_constantes, m);
    bus_suscribir(MSG_KIT_PROPUESTO, al_kit, m);
    bus_suscribir(MSG_KIT_CONFIRMADO, al_confirmado, m);
    bus_suscribir(MSG_RESPUESTA, al_respuesta, m);
    bus_suscribir(MSG_TELEMETRIA, al_telemetria, m);
    bus_suscribir(MSG_NAVEGACION, al_navegacion, m);
    bus_suscribir(MSG_REVOCAR, al_revocar, m);
    bus_suscribir(MSG_LOCALIZADO, al_localizado, m);
    bus_suscribir(MSG_COFRE, al_cofre, m);
    bus_suscribir(MSG_ENLACE, al_enlace, m);
    bus_suscribir(MSG_LIDAR, al_lidar, m);
}

static void kit_completo(msg_kit_t *k)
{
    static const char *const TODO[] = { "M1", "M2", "M3", "M4", "A5", "R6", "C7", "H8" };
    memset(k, 0, sizeof *k);
    for (int i = 0; i < 8; i++) memcpy(k->comp[i], TODO[i], 3);
    k->n = 8;
    k->urgencia = URG_INMEDIATA;
    strcpy(k->motivo, "la IA no ha contestado: cofre completo");
}

static void lista_kit(const msg_kit_t *k, char *s, size_t n)
{
    s[0] = 0;
    for (int i = 0; i < k->n; i++) { strncat(s, k->comp[i], n - strlen(s) - 1); if (i < k->n - 1) strncat(s, " ", n - strlen(s) - 1); }
}

void mision_paso(mision_t *m, double t, double dt)
{
    (void)dt;
    m->t = t;
    const perfil_t *p = &m->perfil;
    double tf = t - m->t_fase;
    switch (m->fase) {
    case F_VETO:
        if (tf >= VETO_S) {
            mision_evento(m, t, m->enlace_ok ? "Nadie veta en %.0f s: despega" : "Sin enlace y nadie veta en %.0f s: despega", VETO_S);
            a_fase(m, F_DESPEGUE, t);
        }
        break;
    case F_DESPEGUE:          if (cumplida(m, ORD_DESPEGAR)) a_fase(m, F_TRANSICION_IDA, t); break;
    case F_TRANSICION_IDA:    if (tf >= T_TRANSICION) a_fase(m, F_CRUCERO_IDA, t); break;
    case F_CRUCERO_IDA: {
        double d = mision_distancia_base(m);
        if (cumplida(m, ORD_IR_A)) a_fase(m, F_LLEGADA, t);
        else if (m->hay_tel && m->tel.energia_wh < p->reserva_wh + (d / p->v_crucero_ms) * p->p_crucero_w / 3600 + 150)
            abortar(m, t, RES_ABORTADA_ENERGIA, "Energía justa para volver");
        else if (m->nav.fuente == NAV_INERCIAL && m->nav.incertidumbre_m > INCERT_MAX) {
            char txt[100];
            snprintf(txt, sizeof txt, "Sin GPS ni cámara y ya no sabe dónde está (±%.0f m): no encontraría al herido", m->nav.incertidumbre_m);
            abortar(m, t, RES_ABORTADA_NAV, txt);
        }
        break; }
    case F_LLEGADA:
        if (m->localizado && !m->recolocando) {
            if (m->loc.resultado == LOC_VERIFICADO) {
                if (m->loc.error_m > RECOLOCA_MIN) {
                    mision_evento(m, t, "Se recoloca %.0f m para quedar encima del herido", m->loc.error_m);
                    ordenar(ORD_IR_A, m->loc.lat, m->loc.lon, ALT_ENTREGA);
                    m->recolocando = 1;
                } else m->recolocando = 2;
            } else if (m->loc.resultado == LOC_HUMANITARIO) {
                mision_evento(m, t, "Herido sin verificar: modo humanitario. Avisa al servicio sanitario con su posición");
                abortar(m, t, RES_HUMANITARIO, "No baja material a quien no puede verificar");
            } else abortar(m, t, RES_NO_ENCONTRADO, "No encuentra a nadie");
        }
        /* encima del herido: el LiDAR busca un hueco limpio para el cable */
        if (m->fase == F_LLEGADA && m->hueco_paso == 0 && (m->recolocando == 2 || (m->recolocando == 1 && cumplida(m, ORD_IR_A)))) {
            mensaje_t h = { .tipo = MSG_HUECO_PEDIR };
            h.u.hueco.lat = m->loc.lat;
            h.u.hueco.lon = m->loc.lon;
            m->lidar.hueco = HUECO_NADA;
            bus_publicar(&h);
            m->hueco_paso = 1;
            m->t_hueco = t;
        }
        if (m->fase == F_LLEGADA && m->hueco_paso == 1) {
            if (m->lidar.hueco == HUECO_AL_LADO) {
                mision_evento(m, t, "Hay ramas o cables encima del herido: baja el cofre en un hueco a %.0f m", m->lidar.aparte_m);
                ordenar(ORD_IR_A, m->lidar.lat, m->lidar.lon, ALT_ENTREGA);
                m->hueco_paso = 2;
            } else if (m->lidar.hueco == HUECO_ENCIMA) m->hueco_paso = 3;
            else if (m->lidar.hueco == HUECO_NINGUNO) {
                mision_evento(m, t, "No hay hueco limpio a menos de 8 m: baja con cuidado donde está");
                m->hueco_paso = 3;
            } else if (t - m->t_hueco > HUECO_MAX) {
                mision_evento(m, t, "El LiDAR no contesta: baja el cofre sin comprobar qué hay debajo");
                m->hueco_paso = 3;
            }
        }
        if (m->fase == F_LLEGADA && m->hueco_paso == 2 && cumplida(m, ORD_IR_A)) m->hueco_paso = 3;
        if (m->fase == F_LLEGADA && m->hueco_paso == 3) {
            if (!m->kit_listo) kit_completo(&m->kit);
            char lista[40];
            lista_kit(&m->kit, lista, sizeof lista);
            mision_evento(m, t, "La IA propone %s (urgencia %s)", lista,
                          m->kit.urgencia == URG_INMEDIATA ? "inmediata" : m->kit.urgencia == URG_URGENTE ? "urgente" : "demorable");
            mision_evento(m, t, "Por qué: %s", m->kit.motivo);   /* aparte: los dos juntos no caben en un evento */
            a_fase(m, F_CONFIRMACION, t);
        } else if (m->fase == F_LLEGADA && tf > BUSQUEDA_MAX)
            abortar(m, t, RES_NO_ENCONTRADO, "La búsqueda no termina");
        break;
    case F_CONFIRMACION:
        if (m->kit_confirmado) { mision_evento(m, t, "Confirma el kit %s", m->confirmado_por); a_fase(m, F_ENTREGA, t); }
        else if (tf > CONFIRMA_MAX) {
            mision_evento(m, t, "Nadie confirma en %.0f s%s: actúa con lo propuesto", CONFIRMA_MAX, m->enlace_ok ? "" : " (sin enlace)");
            a_fase(m, F_ENTREGA, t);
        }
        break;
    case F_ENTREGA:
        if (!m->cofre_pedido) {
            mensaje_t c = { .tipo = MSG_ORDEN_COFRE };
            c.u.orden_cofre.accion = COFRE_BAJAR;
            bus_publicar(&c);
            m->cofre_pedido = 1;
        }
        if (m->cofre.entregado && !m->cofre_avisado) {
            m->cofre_avisado = 1;
            m->t_cofre_suelo = t;
            mision_evento(m, t, "Cofre en el suelo junto al herido; recoge el cable");
            mensaje_t c = { .tipo = MSG_COFRE_EN_SUELO };
            bus_publicar(&c);
        }
        if (m->cofre.fallo && m->cofre.estado == CF_RECOGIDO && !m->cofre_avisado) {
            m->resultado = RES_NO_ENTREGADO;
            mision_evento(m, t, "El cofre no llega al suelo: lo recoge");
            abortar(m, t, RES_NO_ENTREGADO, "Sin entregar");
        }
        else if (m->cofre_avisado && m->cofre.estado == CF_RECOGIDO) a_fase(m, F_TRANSICION_VUELTA, t);
        else if (tf > ENTREGA_MAX) {
            mensaje_t c = { .tipo = MSG_ORDEN_COFRE };
            c.u.orden_cofre.accion = COFRE_CORTAR;
            bus_publicar(&c);
            mision_evento(m, t, "La entrega no termina en %.0f s: corta el cable", ENTREGA_MAX);
            a_fase(m, F_TRANSICION_VUELTA, t);
        }
        break;
    case F_TRANSICION_VUELTA: if (tf >= T_TRANSICION) a_fase(m, F_CRUCERO_VUELTA, t); break;
    case F_CRUCERO_VUELTA:    if (cumplida(m, ORD_IR_A)) a_fase(m, F_ATERRIZAJE, t); break;
    case F_ATERRIZAJE:        if (cumplida(m, ORD_ATERRIZAR) || tf >= T_ATERRIZAJE * 1.5) a_fase(m, F_FIN, t); break;
    default: break;
    }
}
