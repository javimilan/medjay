/* triaje.c: reglas MARCH que proponen compartimentos del cofre y urgencia.
 * Son reglas sencillas y explicables; Marc las revisa. Después se pueden
 * sustituir por un modelo pequeño en ONNX Runtime manteniendo esta interfaz.
 *
 * La zona de la herida (la dice el compañero cuando la IA pregunta) cambia el
 * kit: un torniquete solo sirve en brazos y piernas. En la ingle, la axila o
 * el cuello van gasas hemostáticas y vendaje compresivo; en el tronco no se
 * puede comprimir: plasma y, si cuesta respirar, parches de tórax. */
#include "piezas.h"
#include <stdio.h>
#include <string.h>

static void add(msg_kit_t *k, const char *c)
{
    for (int i = 0; i < k->n; i++) if (!strcmp(k->comp[i], c)) return;
    if (k->n < KIT_MAX) { memcpy(k->comp[k->n], c, 2); k->comp[k->n][2] = 0; k->n++; }
}

void triaje_evaluar_zona(const msg_constantes_t *c, uint8_t motivo, uint8_t zona, msg_kit_t *k)
{
    memset(k, 0, sizeof *k);
    int hemorragia = motivo == MOTIVO_HEMORRAGIA || (c->fc > 110 && c->pas < 100 && c->spo2 >= 92);
    int respira    = motivo == MOTIVO_RESPIRATORIO || (c->spo2 < 92 && c->fr > 25);
    int shock      = motivo == MOTIVO_SHOCK || c->pas < 85;
    int extremidad = zona == ZONA_PIERNA || zona == ZONA_BRAZO;

    if (hemorragia) {
        if (extremidad || zona == ZONA_NO_SABE) { add(k, "M1"); add(k, "M2"); }   /* torniquetes */
        if (zona != ZONA_TRONCO) add(k, "M3");                                      /* gasas hemostáticas */
        add(k, "M4");                                                                /* vendaje */
    }
    if (respira) { if (c->spo2 < 88) add(k, "A5"); add(k, "R6"); }
    if (shock || c->pas < 90 || (hemorragia && (zona == ZONA_TRONCO || zona == ZONA_UNION))) add(k, "C7");
    add(k, "H8");

    /* inmediata: reserva casi agotada, tensión por debajo de 90 o saturación muy baja */
    if (c->irc < 0.35f || c->pas < 90 || c->spo2 < 88) k->urgencia = URG_INMEDIATA;
    else if (c->irc < 0.6f) k->urgencia = URG_URGENTE;
    else k->urgencia = URG_DEMORABLE;

    static const char *const ZONA[] = { "", " pierna;", " brazo;", " unión;", " tronco;" };
    snprintf(k->motivo, sizeof k->motivo, "%s%s%s%s FC %.0f, PAS %.0f, SpO2 %.0f%%",
             hemorragia ? "hemorragia;" : "", respira ? " respiratorio;" : "", shock ? " shock;" : "",
             zona < 5 ? ZONA[zona] : "", c->fc, c->pas, c->spo2);
}

void triaje_evaluar(const msg_constantes_t *c, uint8_t motivo, msg_kit_t *k)
{
    triaje_evaluar_zona(c, motivo, ZONA_NO_SABE, k);
}
