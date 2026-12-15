/* casos.h: los escenarios de prueba. La misma tabla sirve para la simulación
 * del PC (sim_mision) y para QNX (medjay y los procesos que la necesitan). */
#ifndef CASOS_H
#define CASOS_H

#include <stdint.h>
#include "piezas.h"

typedef struct {
    const char *nombre, *descripcion;
    escenario_t escenario;        /* qué le pasa al soldado                      */
    double km, viento;            /* distancia al norte de la base y viento (m/s) */
    uint8_t zona;                 /* dónde está la herida (lo dice el compañero) */
    uint8_t clave_falsa;          /* el aviso viene firmado con otra clave        */
    uint8_t repetir;              /* el enemigo repite un aviso grabado           */
    uint8_t vetar;                /* el mando veta el despegue                    */
    uint8_t incidencias_tq;       /* pinchazo, resbalón y caída del control       */
    uint8_t gps;                  /* 0 bien, 1 inhibido, 2 suplantado (en crucero) */
    uint8_t de_noche;             /* sin odometría visual                         */
    float radio_desde, radio_hasta;   /* inhibición de la radio, s tras el aviso   */
    uint8_t sin_baliza;           /* el monitor del herido no contesta al dron    */
    uint8_t otra_persona;         /* hay otra persona caliente a 15 m             */
    uint8_t enganche;             /* el cable se engancha al bajar                */
    uint8_t cebo;                 /* monitor capturado: el mando lo revoca en vuelo */
    uint8_t cancela;              /* el soldado cancela durante la vibración      */
    uint8_t sin_medico;           /* nadie confirma el kit                        */
    uint8_t arbol;                /* el herido está bajo la copa de un árbol      */
    uint8_t sin_lidar;            /* el LiDAR del dron no funciona               */
    float zanja_m;                /* el herido está en una zanja de esta hondura  */
    const char *matar;            /* proceso que se mata en pleno vuelo           */
    const char *alias;            /* nombre antiguo (en español), también vale    */
} caso_t;

extern const caso_t CASOS[];
extern const int N_CASOS;

const caso_t *caso_por_nombre(const char *nombre);

#endif
