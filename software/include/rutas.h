/* rutas.h: qué proceso recibe cada tipo de mensaje cuando cada pieza corre
 * en su propio proceso (QNX). En el PC no hace falta: todo va por bus.c.
 *
 * Cada proceso se registra con name_attach() como "medjay_<pieza>"
 * (aparece en /dev/name/local/). Quien publica un mensaje se lo manda con
 * MsgSend() a cada pieza de su ruta. Si una pieza no está en marcha (por
 * ejemplo, la estación de tierra), el mensaje se pierde sin parar a nadie.
 */
#ifndef RUTAS_H
#define RUTAS_H

#include "mensajes.h"

typedef enum {
    P_MONITOR = 0,   /* constantes del soldado y baliza UWB (simulados)    */
    P_AVISO,         /* comprueba firma, repetición y revocación           */
    P_MISION,        /* máquina de estados de la misión                    */
    P_TORNIQUETE,    /* lazo de control a 50 Hz                            */
    P_ESCENA,        /* los de fuera y el mundo                            */
    P_VUELO,         /* habla MAVLink con la Pixhawk                       */
    P_RADIO,         /* enlace con el mando, cola, IFF                     */
    P_IA,            /* propone el kit y pregunta por la herida            */
    P_NAVEGACION,    /* GPS, cámara o a estima                             */
    P_BUSCADOR,      /* térmica y baliza UWB                               */
    P_COFRE,         /* cabrestante y registro de la carga                 */
    P_REGISTRO,      /* caja negra                                         */
    P_ESTACION,      /* puente con la estación de tierra                   */
    P__TOTAL
} pieza_t;

extern const char *const NOMBRE_PIEZA[P__TOTAL];

/* RUTAS[tipo] tiene a 1 el bit de cada pieza que recibe ese tipo. */
extern const unsigned RUTAS[MSG__TOTAL];

int pieza_por_nombre(const char *nombre);   /* -1 si no existe */

#endif
