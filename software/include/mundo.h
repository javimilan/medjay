/* mundo.h: lo que en la realidad está fuera del software del dron.
 *
 * Dónde está de verdad el dron (no lo que cree), dónde está el herido, si
 * el enemigo inhibe o falsea el GPS, si inhibe la radio, si es de noche...
 * Lo leen los sensores simulados (GPS, cámara, baliza UWB, cámara térmica) y
 * lo cambia la escena según el caso. El software del dron no lo lee nunca
 * directamente: solo a través de sus sensores.
 *
 * En el PC es una variable; en QNX, memoria compartida (/dev/shmem/medjay_mundo). */
#ifndef MUNDO_H
#define MUNDO_H

#include <stdint.h>

typedef struct {
    /* guerra electrónica */
    uint8_t gps_inhibido;         /* sin señal de GPS                            */
    uint8_t gps_falso;            /* suplantación: el GPS se va desviando        */
    float desvio_ms;              /* a qué velocidad arrastra la posición (m/s)  */
    double t_falso;               /* desde cuándo (reloj de la misión)           */
    uint8_t radio_inhibida;
    uint8_t visual_ok;            /* 0 de noche o con niebla: sin odometría visual */

    /* en el suelo */
    double herido_lat, herido_lon;
    uint8_t baliza_ok;            /* 0 si el monitor del herido no contesta      */
    uint8_t otra_persona;         /* otra persona caliente cerca del herido      */
    double otra_lat, otra_lon;
    uint8_t enganche;             /* algo engancha el cable al bajar el cofre    */
    uint8_t soldado_cancela;      /* el soldado cancela el aviso en la vibración */
    float temp_ambiente;          /* °C                                          */
    float suelo_herido;           /* m: el suelo junto al herido respecto al de la base (zanja < 0) */
    int nobst;                    /* árboles, postes o cables encima del herido   */
    struct { double lat, lon; float radio, altura; } obst[8];
    uint8_t lidar_roto;           /* el LiDAR del dron no funciona               */

    /* el dron de verdad (lo escribe la Pixhawk simulada) */
    double dron_lat, dron_lon;
    float dron_alt;
} mundo_t;

extern mundo_t *mundo;

void mundo_reiniciar(void);       /* todo en calma: GPS y radio bien, de día, 3 °C */

#endif
