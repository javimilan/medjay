/* buscador.c: encontrar al herido correcto en los últimos metros.
 *
 *   - Cámara térmica a 8,5 imágenes por segundo (menos de 9 Hz: queda fuera
 *     del control europeo de exportación de doble uso), encendida solo
 *     cuando el dron está a menos de 60 m del aviso y por debajo de 40 m.
 *     No busca heridos por su cuenta: solo afina dónde está el que avisó.
 *     No se transmite la imagen: se procesa a bordo.
 *   - Baliza UWB del monitor del soldado: el dron manda un reto (un número
 *     nuevo cada vez) y el monitor contesta firmado con la clave del equipo.
 *     Una respuesta grabada no sirve para el siguiente reto: clave de un solo
 *     uso. La baliza da además a qué distancia y en qué dirección está.
 *   - Si la térmica ve a alguien pero ninguna baliza responde bien en 60 s:
 *     modo humanitario (no se verifica que sea nuestro). Si no ve a nadie:
 *     nadie. La misión decide qué hacer. */
#include "piezas.h"
#include "bus.h"
#include "claves.h"
#include "evento.h"
#include "mundo.h"
#include <math.h>
#include <string.h>

#define CERCA_M     60.0
#define ALT_MAX_M   40.0
#define HZ_TERMICA   8.5
#define CAMPO_M     40.0      /* radio que ve la térmica desde 20 m */
#define RETO_S       2.0
#define PLAZO_S     60.0

void buscador_iniciar(buscador_t *b, const uint8_t *clave)
{
    memset(b, 0, sizeof *b);
    b->clave = clave;
    b->semilla = 0x5EED1234u;
}

static uint32_t aleatorio(buscador_t *b) { b->semilla = b->semilla * 1664525u + 1013904223u; return b->semilla; }

static void terminar(buscador_t *b, double t, uint8_t resultado, double lat, double lon, double error_m)
{
    mensaje_t m = { .tipo = MSG_LOCALIZADO };
    m.u.localizado.resultado = resultado;
    m.u.localizado.soldado = b->pedido.soldado;
    m.u.localizado.lat = lat;
    m.u.localizado.lon = lon;
    m.u.localizado.error_m = (float)error_m;
    bus_publicar(&m);
    b->hecho = 1;
    b->activo = 0;
    if (b->termica) evento(t, "buscador", "Cámara térmica apagada tras %d imágenes (8,5 Hz). No se ha transmitido ninguna", b->fotogramas);
    b->termica = 0;
}

/* lo que ve el dron, en metros respecto a donde está de verdad (n, e) */
static void relativo(double lat, double lon, double *dn, double *de)
{
    *dn = (lat - mundo->dron_lat) * 111195.0;
    *de = (lon - mundo->dron_lon) * 111195.0 * cos(mundo->dron_lat * 3.14159265358979 / 180.0);
}

static void al_busqueda(const mensaje_t *msg, void *ctx)
{
    buscador_t *b = ctx;
    b->pedido = msg->u.busqueda;
    b->activo = msg->u.busqueda.activar;
    b->hecho = 0;
    b->t_act = -1;
    b->vistos = 0;
    b->fotogramas = 0;
}

static void al_telemetria(const mensaje_t *msg, void *ctx)
{
    buscador_t *b = ctx;
    b->tel = msg->u.telemetria;
    b->hay_tel = 1;
}

static void al_respuesta(const mensaje_t *msg, void *ctx)
{
    buscador_t *b = ctx;
    const msg_baliza_respuesta_t *r = &msg->u.baliza;
    if (!b->activo || b->hecho) return;
    if (r->nonce != b->nonce || !firma8_ok(b->clave, "UWB", r->nonce, r->soldado, r->mac)) {
        evento(b->t, "buscador", "Respuesta de baliza con firma mala o reto viejo: se ignora");
        return;
    }
    if (r->soldado != b->pedido.soldado) {
        evento(b->t, "buscador", "Contesta la baliza del soldado %u, pero el aviso era del %u: no es él", r->soldado, b->pedido.soldado);
        return;
    }
    /* el herido está en (dn, de) respecto al dron; el dron cree estar en tel */
    double lat = b->tel.lat + r->dn / 111195.0;
    double lon = b->tel.lon + r->de / (111195.0 * cos(b->tel.lat * 3.14159265358979 / 180.0));
    double d = sqrt((double)r->dn * r->dn + (double)r->de * r->de);
    evento(b->t, "buscador", "Baliza UWB verificada: es el soldado %u (firma de un solo uso). Está a %.0f m", r->soldado, d);
    terminar(b, b->t, LOC_VERIFICADO, lat, lon, d);
}

void buscador_conectar(buscador_t *b)
{
    bus_suscribir(MSG_BUSQUEDA, al_busqueda, b);
    bus_suscribir(MSG_TELEMETRIA, al_telemetria, b);
    bus_suscribir(MSG_BALIZA_RESPUESTA, al_respuesta, b);
}

void buscador_paso(buscador_t *b, double t)
{
    b->t = t;
    if (!b->activo || b->hecho || !b->hay_tel) return;
    int cerca = distancia_m(b->tel.lat, b->tel.lon, b->pedido.lat, b->pedido.lon) < CERCA_M && b->tel.alt_m <= ALT_MAX_M;
    if (!cerca) return;
    if (b->t_act < 0) b->t_act = t;

    /* cámara térmica, solo aquí */
    if (!b->termica) {
        b->termica = 1;
        evento(t, "buscador", "Cámara térmica encendida a 8,5 Hz, solo para estos últimos metros");
    }
    if (t >= b->t_foto) {
        b->t_foto = t + 1.0 / HZ_TERMICA;
        b->fotogramas++;
        int vistos = 0;
        double dn, de;
        relativo(mundo->herido_lat, mundo->herido_lon, &dn, &de);
        if (sqrt(dn * dn + de * de) < CAMPO_M) { vistos++; b->ter_dn = dn; b->ter_de = de; }
        if (mundo->otra_persona) {
            double on, oe;
            relativo(mundo->otra_lat, mundo->otra_lon, &on, &oe);
            if (sqrt(on * on + oe * oe) < CAMPO_M) vistos++;
        }
        if (vistos > b->vistos) {
            b->vistos = vistos;
            evento(t, "buscador", "La térmica ve %d persona%s", vistos, vistos > 1 ? "s: la baliza dirá cuál es" : "");
        }
    }

    /* reto a la baliza UWB */
    if (t >= b->t_reto) {
        b->t_reto = t + RETO_S;
        b->nonce = aleatorio(b);
        mensaje_t m = { .tipo = MSG_BALIZA_RETO };
        m.u.reto.nonce = b->nonce;
        bus_publicar(&m);
    }

    if (t - b->t_act > PLAZO_S) {
        if (b->vistos) {
            double lat = b->tel.lat + b->ter_dn / 111195.0;
            double lon = b->tel.lon + b->ter_de / (111195.0 * cos(b->tel.lat * 3.14159265358979 / 180.0));
            evento(t, "buscador", "Ninguna baliza contesta en %.0f s y la térmica ve a alguien: herido sin verificar", PLAZO_S);
            terminar(b, t, LOC_HUMANITARIO, lat, lon, sqrt(b->ter_dn * b->ter_dn + b->ter_de * b->ter_de));
        } else {
            evento(t, "buscador", "Ni baliza ni nadie en la térmica en %.0f s", PLAZO_S);
            terminar(b, t, LOC_NADIE, b->tel.lat, b->tel.lon, 0);
        }
    }
}
