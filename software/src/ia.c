/* ia.c: la IA que propone el material. Va en su propio proceso: si se cuelga,
 * el supervisor la levanta y el vuelo ni se entera.
 *
 *   - Con el aviso propone un kit provisional (reglas MARCH de triaje.c, que
 *     después se pueden cambiar por un modelo pequeño en ONNX).
 *   - Al llegar, pregunta por el altavoz del dron dónde está la herida.
 *     Con la respuesta del compañero (o del herido) ajusta el kit: en el
 *     tronco o en la ingle no sirve un torniquete.
 *   - Solo propone. Lo confirma el compañero, el herido o el médico a
 *     distancia; si nadie contesta, la misión actúa con lo propuesto.
 *   - No guarda nada que no pueda reconstruir: si la reinician, vuelve a
 *     pedir lo que le falte. */
#include "piezas.h"
#include "bus.h"
#include "evento.h"
#include <string.h>

static const char *const ZONA[] = { "no se sabe", "pierna", "brazo", "ingle, axila o cuello", "tronco" };

void ia_iniciar(ia_t *a) { memset(a, 0, sizeof *a); a->fase = -1; }

static void proponer(ia_t *a, double t)
{
    uint8_t motivo = a->hay_aviso ? a->aviso.motivo : 0;
    if (!motivo) constantes_criticas(&a->ult, &motivo);
    mensaje_t m = { .tipo = MSG_KIT_PROPUESTO };
    triaje_evaluar_zona(&a->ult, motivo, a->zona, &m.u.kit);
    bus_publicar(&m);
    a->propuestas++;
    (void)t;
}

static void al_aviso(const mensaje_t *msg, void *ctx)
{
    ia_t *a = ctx;
    a->aviso = msg->u.aviso_valido;
    a->hay_aviso = 1;
    proponer(a, a->t);
}

static void al_constantes(const mensaje_t *msg, void *ctx) { ((ia_t *)ctx)->ult = msg->u.constantes; }

static void al_estado(const mensaje_t *msg, void *ctx)
{
    ia_t *a = ctx;
    int f = msg->u.estado.fase;
    if (f == a->fase) return;
    a->fase = f;
    if (f == F_LLEGADA && !a->preguntado) {
        a->preguntado = 1;
        mensaje_t p = { .tipo = MSG_PREGUNTA };
        p.u.pregunta.que = 1;
        strcpy(p.u.pregunta.texto, "¿Dónde está la herida? Pierna, brazo, ingle o axila, o tronco");
        bus_publicar(&p);
        evento(msg->u.estado.t, "ia", "Pregunta por el altavoz: «¿Dónde está la herida?»");
        if (!a->hay_aviso) proponer(a, msg->u.estado.t);     /* por si la han reiniciado */
    }
}

static void al_respuesta(const mensaje_t *msg, void *ctx)
{
    ia_t *a = ctx;
    const msg_respuesta_t *r = &msg->u.respuesta;
    if (!r->zona || r->zona == a->zona) return;
    a->zona = r->zona;
    evento(a->t, "ia", "El %s dice que la herida está en: %s. Ajusta el kit", r->quien == 1 ? "herido" : "compañero",
           r->zona < 5 ? ZONA[r->zona] : "?");
    proponer(a, a->t);
}

void ia_conectar(ia_t *a)
{
    bus_suscribir(MSG_AVISO_VALIDO, al_aviso, a);
    bus_suscribir(MSG_CONSTANTES, al_constantes, a);
    bus_suscribir(MSG_ESTADO_MISION, al_estado, a);
    bus_suscribir(MSG_RESPUESTA, al_respuesta, a);
}

void ia_paso(ia_t *a, double t) { a->t = t; }
