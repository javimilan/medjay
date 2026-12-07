/* rutas.c: tabla de destinos de cada mensaje (ver rutas.h). */
#include "rutas.h"
#include <string.h>

const char *const NOMBRE_PIEZA[P__TOTAL] = {
    "monitor", "aviso", "mision", "torniquete", "escena", "vuelo", "radio", "ia",
    "navegacion", "buscador", "cofre", "registro", "estacion"
};

#define A(p) (1u << (p))
#define EST A(P_ESTACION)

const unsigned RUTAS[MSG__TOTAL] = {
    [MSG_CONSTANTES]         = A(P_MISION) | A(P_IA) | EST,
    [MSG_AVISO]              = A(P_AVISO) | A(P_ESCENA),          /* la escena hace de enemigo que graba el aviso */
    [MSG_AVISO_VALIDO]       = A(P_MISION) | A(P_IA) | A(P_ESCENA) | EST,
    [MSG_VETO]               = A(P_MISION),
    [MSG_KIT_PROPUESTO]      = A(P_MISION) | A(P_ESCENA) | EST,
    [MSG_KIT_CONFIRMADO]     = A(P_MISION),
    [MSG_COFRE_EN_SUELO]     = A(P_ESCENA) | EST,
    [MSG_ORDEN_TORNIQUETE]   = A(P_TORNIQUETE) | A(P_MONITOR) | EST,
    [MSG_PRESION]            = EST,
    [MSG_ESTADO_MISION]      = A(P_ESCENA) | A(P_RADIO) | A(P_IA) | A(P_BUSCADOR) | EST,
    [MSG_ORDEN_VUELO]        = A(P_VUELO),
    [MSG_TELEMETRIA]         = A(P_MISION) | A(P_NAVEGACION) | A(P_RADIO) | A(P_BUSCADOR) | A(P_COFRE) | EST,
    [MSG_SENSORES_NAV]       = A(P_NAVEGACION),
    [MSG_NAVEGACION]         = A(P_MISION) | EST,
    [MSG_SUBIDA]             = A(P_RADIO),
    [MSG_ENLACE]             = A(P_MISION) | EST,
    [MSG_REVOCAR]            = A(P_AVISO) | A(P_MISION),
    [MSG_AUTORIZA_DESINFLAR] = A(P_TORNIQUETE),
    [MSG_PREGUNTA]           = A(P_ESCENA) | EST,
    [MSG_RESPUESTA]          = A(P_IA) | A(P_MISION) | EST,
    [MSG_BUSQUEDA]           = A(P_BUSCADOR),
    [MSG_BALIZA_RETO]        = A(P_MONITOR),
    [MSG_BALIZA_RESPUESTA]   = A(P_BUSCADOR),
    [MSG_LOCALIZADO]         = A(P_MISION) | EST,
    [MSG_ORDEN_COFRE]        = A(P_COFRE),
    [MSG_COFRE]              = A(P_MISION) | EST,
    [MSG_EVENTO]             = A(P_REGISTRO) | EST,
    [MSG_IFF]                = A(P_ESCENA),
    [MSG_HUECO_PEDIR]        = A(P_BUSCADOR),                    /* el LiDAR va en el proceso buscador */
    [MSG_LIDAR]              = A(P_MISION) | A(P_COFRE) | EST,
};

int pieza_por_nombre(const char *nombre)
{
    for (int i = 0; i < P__TOTAL; i++)
        if (strcmp(NOMBRE_PIEZA[i], nombre) == 0) return i;
    return -1;
}
