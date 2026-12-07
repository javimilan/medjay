/* lidar.c: el LiDAR del dron en los últimos metros (ver lidar.h).
 *
 * Para qué sirve:
 *   1. Saber la altura real. El dron vuela con la altura sobre la base, pero el
 *      herido puede estar en una zanja o en una ladera. El altímetro mide lo
 *      que hay debajo y el cofre frena los últimos 2 m (0,2 m/s en vez de 0,5).
 *   2. No enganchar el cable. Antes de bajar el cofre, un barrido del escáner
 *      mira si hay ramas, postes o cables encima del herido. Si los hay, busca
 *      el hueco limpio más cercano (como mucho a 8 m, con 1,5 m libres
 *      alrededor) y el dron se mueve ahí. El compañero recoge el cofre a pocos
 *      metros; un cofre enganchado en un árbol no le sirve a nadie.
 *
 * Lo que no hace: no busca heridos (eso lo decide el aviso y lo confirma la
 * baliza) y no transmite la nube de puntos: se usa a bordo y se tira. */
#include "piezas.h"
#include "bus.h"
#include "evento.h"
#include "mundo.h"
#include <math.h>
#include <string.h>

#define M_POR_GRADO   111195.0
#define ALT_ENCIENDE  45.0      /* m: el altímetro se enciende por debajo de esto */
#define LIBRE_M        1.5      /* radio libre que necesita el cable            */
#define HUECO_MAX_M    8.0      /* más lejos, el compañero no lo ve caer        */
#define BARRIDO_S      2.0      /* lo que tarda un barrido completo             */
#define PUBLICA_S      0.5

/* ---------- el sensor simulado ---------- */

static double cosd(double g) { return cos(g * 3.14159265358979 / 180.0); }

/* metros al norte y al este de (lat0, lon0) */
static void rel(double lat0, double lon0, double lat, double lon, double *n, double *e)
{
    *n = (lat - lat0) * M_POR_GRADO;
    *e = (lon - lon0) * M_POR_GRADO * cosd(lat0);
}

/* altura del suelo y de lo que tiene encima en un punto (n, e) respecto al dron */
static void terreno(double n, double e, float *suelo, float *encima)
{
    double hn, he;
    rel(mundo->dron_lat, mundo->dron_lon, mundo->herido_lat, mundo->herido_lon, &hn, &he);
    *suelo = (float)(hypot(n - hn, e - he) < 3.0 ? mundo->suelo_herido : 0.0);
    *encima = 0;
    for (int i = 0; i < mundo->nobst; i++) {
        double on, oe;
        rel(mundo->dron_lat, mundo->dron_lon, mundo->obst[i].lat, mundo->obst[i].lon, &on, &oe);
        if (hypot(n - on, e - oe) < mundo->obst[i].radio && mundo->obst[i].altura > *encima) *encima = mundo->obst[i].altura;
    }
}

int lidar_medir(void *ctx, int barrido, lidar_muestra_t *m)
{
    (void)ctx;
    memset(m, 0, sizeof *m);
    if (mundo->lidar_roto) return -1;
    float suelo, encima;
    terreno(0, 0, &suelo, &encima);
    m->agl_m = mundo->dron_alt - suelo - encima;
    m->agl_ok = mundo->dron_alt > 0.3f && m->agl_m < 100;
    if (!barrido) return 0;
    m->barrido = 1;
    for (int r = 0; r <= 12; r++)
        for (int a = 0; a < 16; a++) {
            if (r == 0 && a > 0) break;
            double ang = a * 2 * 3.14159265358979 / 16;
            float dn = (float)(r * cos(ang)), de = (float)(r * sin(ang));
            terreno(dn, de, &suelo, &encima);
            m->p[m->n].dn = dn;
            m->p[m->n].de = de;
            m->p[m->n].altura = encima;
            m->n++;
        }
    return 0;
}

/* ---------- la pieza ---------- */

void lidar_iniciar(lidar_t *l, lidar_leer_t leer, void *ctx)
{
    memset(l, 0, sizeof *l);
    l->leer = leer;
    l->ctx = ctx;
    l->fase = -1;
    l->t_pub = -1e9;
}

static void al_telemetria(const mensaje_t *m, void *ctx) { lidar_t *l = ctx; l->tel = m->u.telemetria; l->hay_tel = 1; }
static void al_estado(const mensaje_t *m, void *ctx) { ((lidar_t *)ctx)->fase = m->u.estado.fase; }
static void al_pedir(const mensaje_t *m, void *ctx) { lidar_t *l = ctx; l->pedido = m->u.hueco; l->pedido_pendiente = 1; }

void lidar_conectar(lidar_t *l)
{
    bus_suscribir(MSG_TELEMETRIA, al_telemetria, l);
    bus_suscribir(MSG_ESTADO_MISION, al_estado, l);
    bus_suscribir(MSG_HUECO_PEDIR, al_pedir, l);
}

/* ¿está libre el punto i y lo que tiene a menos de LIBRE_M? */
static int libre(const lidar_muestra_t *s, int i)
{
    for (int j = 0; j < s->n; j++)
        if (s->p[j].altura > 0.3f && hypot(s->p[j].dn - s->p[i].dn, s->p[j].de - s->p[i].de) < LIBRE_M) return 0;
    return s->p[i].altura <= 0.3f;
}

static void publicar(lidar_t *l, double t, const lidar_muestra_t *s, int ok)
{
    mensaje_t m = { .tipo = MSG_LIDAR };
    m.u.lidar.t = (float)t;
    m.u.lidar.agl_m = ok ? s->agl_m : 0;
    m.u.lidar.agl_ok = (uint8_t)(ok && s->agl_ok);
    m.u.lidar.hueco = l->hueco;
    m.u.lidar.lat = l->hueco_lat;
    m.u.lidar.lon = l->hueco_lon;
    m.u.lidar.aparte_m = (float)l->aparte;
    m.u.lidar.emision_s = (float)l->emision_s;
    bus_publicar(&m);
    l->t_pub = t;
}

static void buscar_hueco(lidar_t *l, double t, const lidar_muestra_t *s)
{
    /* el herido respecto al dron, con las coordenadas que cree el dron */
    double hn, he;
    rel(l->tel.lat, l->tel.lon, l->pedido.lat, l->pedido.lon, &hn, &he);
    int mejor = -1, obstruido = 0;
    double dmejor = 1e9;
    for (int i = 0; i < s->n; i++) {
        double d = hypot(s->p[i].dn - hn, s->p[i].de - he);
        if (d < 1.0 && s->p[i].altura > 0.3f) obstruido = 1;
        if (d <= HUECO_MAX_M && d < dmejor && libre(s, i)) { dmejor = d; mejor = i; }
    }
    if (!obstruido && mejor >= 0 && dmejor <= 1.5) {
        l->hueco = HUECO_ENCIMA;
        l->hueco_lat = l->pedido.lat;
        l->hueco_lon = l->pedido.lon;
        l->aparte = 0;
        evento(t, "lidar", "Barrido de %.0f s a 905 nm: nada encima del herido, el cable baja limpio", BARRIDO_S);
    } else if (mejor >= 0) {
        l->hueco = HUECO_AL_LADO;
        l->hueco_lat = l->tel.lat + s->p[mejor].dn / M_POR_GRADO;
        l->hueco_lon = l->tel.lon + s->p[mejor].de / (M_POR_GRADO * cosd(l->tel.lat));
        l->aparte = dmejor;
        evento(t, "lidar", "Barrido de %.0f s a 905 nm: ramas de hasta %.0f m encima del herido; hueco limpio a %.0f m",
               BARRIDO_S, s->agl_ok ? (double)(l->tel.alt_m - s->agl_m) : 0.0, dmejor);
    } else {
        l->hueco = HUECO_NINGUNO;
        l->aparte = 0;
        evento(t, "lidar", "Barrido de %.0f s a 905 nm: no hay hueco limpio a menos de %.0f m", BARRIDO_S, HUECO_MAX_M);
    }
}

void lidar_paso(lidar_t *l, double t, double dt)
{
    l->t = t;
    int cerca = l->hay_tel && l->fase >= F_LLEGADA && l->fase <= F_ENTREGA && l->tel.alt_m < ALT_ENCIENDE;
    if (!cerca && !l->pedido_pendiente) return;
    lidar_muestra_t s;
    int barrido = l->pedido_pendiente;
    int ok = l->leer && l->leer(l->ctx, barrido, &s) == 0;
    l->emision_alt_s += dt;
    if (!ok) {
        if (!l->avisado_roto) { l->avisado_roto = 1; evento(t, "lidar", "El LiDAR no contesta: el cofre bajará sin saber qué hay debajo"); }
        l->pedido_pendiente = 0;
        return;
    }
    if (barrido && s.barrido) {
        l->emision_s += BARRIDO_S;
        l->pedido_pendiente = 0;
        buscar_hueco(l, t, &s);
        publicar(l, t, &s, ok);
        return;
    }
    if (t - l->t_pub >= PUBLICA_S) publicar(l, t, &s, ok);
}
