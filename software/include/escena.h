/* escena.h: los que no van en el dron, y lo que pasa en el mundo, según el caso.
 *
 * La misma pieza para la simulación del PC y para QNX. Lo que cambia entre
 * los dos (cómo se pincha el manguito o cómo se mata un proceso) llega por
 * las funciones de escena_ops_t. */
#ifndef ESCENA_H
#define ESCENA_H

#include "casos.h"
#include "mensajes.h"

typedef struct {
    void (*fuga)(void *ctx, double fuga);                 /* pinchazo en el manguito          */
    void (*resbala)(void *ctx, double caida, double aop); /* el manguito resbala              */
    void (*matar)(void *ctx, const char *proceso);        /* mata un proceso (QNX: SIGKILL)   */
    void (*dice)(void *ctx, double t, const char *texto); /* para enseñar lo que hace la escena */
    void *ctx;
    double t_incidencias[3];      /* s desde que se pone el manguito: pinchazo, resbalón, caída */
} escena_ops_t;

typedef struct {
    const caso_t *c;
    escena_ops_t ops;
    int manual;                   /* el mando y el médico los hace una persona (estación) */
    int fase, vetado, confirmado, respondido, repetida, revocado, matado, ev_tq, iff_visto, enemigo_grabo;
    double t, t_fase, t_aviso, t_cofre, t_pregunta, t_manguito, t_manguito_tq, t_crucero;
    msg_kit_t kit;
    int hay_kit;
    uint8_t grabada[AVISO_BYTES];
} escena_t;

void escena_iniciar(escena_t *e, const caso_t *c, escena_ops_t ops, double base_lat, double base_lon);
void escena_conectar(escena_t *e);
/* t: reloj de la misión. t_tq: reloj del torniquete (en el PC el mismo; en QNX, tiempo real) */
void escena_paso(escena_t *e, double t, double t_tq);
/* 1 cuando la misión ha terminado y el torniquete ha tenido su tiempo */
int  escena_terminada(const escena_t *e, double t, double t_tq, double tiempo_torniquete);

#endif
