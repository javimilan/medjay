/* manguito.h: mensajes entre el control del torniquete y el manguito.
 *
 * El proceso manguito hace de hardware: simula el manguito sobre el muslo,
 * la bomba, la válvula y el sensor de presión. En el dron real serían un
 * driver. El control le habla con MsgSend() cada 20 ms: primero lee la
 * presión y después escribe cuánto bombear y cuánto abrir la válvula.
 *
 * Vigilancia: si el control pasa 100 ms sin escribir, el manguito para la
 * bomba y cierra la válvula. Así, si el proceso de control se cae, la presión
 * se mantiene (solo baja por la fuga) hasta que HAM lo reinicia. */
#ifndef MANGUITO_H
#define MANGUITO_H

#include "cabecera_qnx.h"

#define MANGUITO_NOMBRE "medjay_manguito"
#define MANGUITO_VIGILANCIA_S 0.1

enum {
    MG_LEER = 1,       /* devuelve la medida del sensor                          */
    MG_ESCRIBIR,       /* bomba y válvula (0..1), y si está apretando y a cuánto  */
    MG_INCIDENCIA,     /* para las pruebas: pinchazo o que resbale                */
    MG_ESTADO,         /* devuelve el estado y las métricas                      */
    MG_SALIR
};

typedef struct {
    cabecera_t cab;               /* tipo MEDJAY_TIPO_MANGUITO, subtipo MG_...  */
    uint8_t activo;
    uint8_t relleno[3];
    float u_bomba, u_valvula;     /* MG_ESCRIBIR                                 */
    float objetivo;               /* MG_ESCRIBIR, mmHg                           */
    float fuga;                   /* MG_INCIDENCIA: nueva fuga (1/s); < 0 no la cambia   */
    float caida, nueva_aop;       /* MG_INCIDENCIA: si caida > 0, resbala esos mmHg      */
} manguito_pide_t;

typedef struct {
    float t;                      /* s desde que arrancó el manguito             */
    float medida;                 /* lo que da el sensor (±1 mmHg)               */
    float presion, aop;           /* presión real y de oclusión arterial         */
    float u_bomba, u_valvula;
    float t_alcanza, pct_dentro, p_min, t_sangrando;   /* métricas, como en el PC */
    uint8_t vigilancia;           /* 1 si la vigilancia ha parado la bomba       */
    uint8_t activo;
} manguito_responde_t;

#endif
