/* bus.h: reparto de mensajes entre piezas.
 *
 * Las piezas solo publican mensajes y reciben los que les interesan, así que
 * no saben si el bus es de memoria o de procesos. Hay dos versiones:
 *
 *   src/bus.c      PC: cola en memoria y todas las piezas en un programa.
 *   src/bus_qnx.c  QNX: cada pieza es un proceso. Los mensajes van con
 *                  MsgSend()/MsgReceive()/MsgReply() a la pieza que toque
 *                  según src/rutas.c.
 */
#ifndef BUS_H
#define BUS_H

#include "mensajes.h"

typedef void (*manejador_t)(const mensaje_t *m, void *ctx);

void bus_iniciar(void);
int  bus_suscribir(tipo_msg_t tipo, manejador_t f, void *ctx);   /* 0 bien, -1 lleno */
int  bus_publicar(const mensaje_t *m);                            /* 0 bien, -1 no llegó a alguno */
int  bus_repartir(void);                                          /* devuelve cuántos entregó */

/* ---- Solo en QNX (bus_qnx.c) ----
 * bus_abrir: registra el proceso como "medjay_<pieza>" y arranca el hilo que
 *   recibe. Con pieza NULL solo envía (lo usa el lanzador).
 * bus_esperar: espera hasta `segundos` a que llegue algo y lo reparte.
 * bus_salida_pedida: 1 si alguien pidió salir (el lanzador, Ctrl+C o SIGTERM).
 * bus_pedir_salida: pide a otra pieza que termine. */
int  bus_abrir(const char *pieza);
void bus_cerrar(void);
int  bus_esperar(double segundos);
int  bus_salida_pedida(void);
int  bus_pedir_salida(const char *pieza);

#endif
