/* cabecera_qnx.h: cabecera de los mensajes propios entre procesos de QNX.
 *
 * Todo mensaje de QNX empieza por un tipo de 16 bits. Los nuestros van por
 * encima de _IO_MAX para no confundirse con los de E/S del sistema, como el
 * _IO_CONNECT que llega cuando otro proceso hace name_open(). */
#ifndef CABECERA_QNX_H
#define CABECERA_QNX_H

#include <stdint.h>
#include <sys/iomsg.h>

#define MEDJAY_TIPO_BUS      (_IO_MAX + 0x41)   /* mensajes entre piezas (bus_qnx.c) */
#define MEDJAY_TIPO_MANGUITO (_IO_MAX + 0x42)   /* control <-> manguito (manguito.h) */

typedef struct {
    uint16_t tipo;
    uint16_t subtipo;
} cabecera_t;

#endif
