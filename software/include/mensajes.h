/* mensajes.h: el contrato común entre las piezas del sistema.
 *
 * Hoy (en el PC) los mensajes viajan por un bus en memoria (bus.c).
 * En QNX cada pieza será un proceso y estos mismos structs viajarán con
 * MsgSend/MsgReceive/MsgReply. Por eso no llevan punteros: se copian tal cual.
 *
 * Cambiar este archivo afecta a todos: avisad en docs/estado.md antes.
 */
#ifndef MENSAJES_H
#define MENSAJES_H

#include <stdint.h>

typedef enum {
    MSG_CONSTANTES = 1,    /* monitor   -> triaje, misión, estación          */
    MSG_AVISO,             /* monitor   -> aviso   (trama LoRa de 20 bytes)   */
    MSG_AVISO_VALIDO,      /* aviso     -> misión  (ya verificada)            */
    MSG_VETO,              /* puesto de mando -> misión                       */
    MSG_KIT_PROPUESTO,     /* triaje    -> misión, estación                   */
    MSG_KIT_CONFIRMADO,    /* médico    -> misión                             */
    MSG_COFRE_EN_SUELO,    /* misión    -> compañero (simulado), estación     */
    MSG_ORDEN_TORNIQUETE,  /* compañero -> torniquete                         */
    MSG_PRESION,           /* torniquete -> misión, estación                  */
    MSG_ESTADO_MISION,     /* misión    -> estación                           */
    MSG_ORDEN_VUELO,       /* misión    -> vuelo (que lo pasa a MAVLink)      */
    MSG_TELEMETRIA,        /* vuelo     -> misión, navegación, estación       */
    MSG_SENSORES_NAV,      /* vuelo (GPS de la Pixhawk y cámara) -> navegación */
    MSG_NAVEGACION,        /* navegación -> misión, estación                  */
    MSG_SUBIDA,            /* mando y médico -> radio (lo que sube del suelo) */
    MSG_ENLACE,            /* radio     -> misión, estación                   */
    MSG_REVOCAR,           /* radio (del mando) -> aviso, misión              */
    MSG_AUTORIZA_DESINFLAR,/* radio (del médico) -> torniquete                */
    MSG_PREGUNTA,          /* ia        -> compañero (altavoz del dron)       */
    MSG_RESPUESTA,         /* compañero o herido -> ia, misión                */
    MSG_BUSQUEDA,          /* misión    -> buscador                           */
    MSG_BALIZA_RETO,       /* buscador  -> monitor del soldado (UWB)          */
    MSG_BALIZA_RESPUESTA,  /* monitor   -> buscador                           */
    MSG_LOCALIZADO,        /* buscador  -> misión, estación                   */
    MSG_ORDEN_COFRE,       /* misión    -> cofre (cabrestante)                */
    MSG_COFRE,             /* cofre     -> misión, estación                   */
    MSG_EVENTO,            /* cualquiera -> caja negra, estación              */
    MSG_IFF,               /* radio     -> defensa aérea amiga                */
    MSG_HUECO_PEDIR,       /* misión    -> lidar: busca dónde bajar el cofre   */
    MSG_LIDAR,             /* lidar     -> misión, cofre, estación             */
    MSG__TOTAL
} tipo_msg_t;

/* Constantes vitales del soldado (las manda el monitor cada segundo). */
typedef struct {
    float t;                  /* s desde el inicio de la simulación          */
    float fc;                 /* frecuencia cardiaca, lpm                    */
    float temp;               /* temperatura de la piel, °C                  */
    float movimiento;         /* acelerómetro: 0 quieto .. 1 corriendo        */
    uint8_t spo2_fiable;      /* 0 si el frío, el shock o el movimiento la falsean */
    float spo2;               /* saturación de oxígeno, %                    */
    float pas;                /* presión arterial sistólica, mmHg            */
    float fr;                 /* frecuencia respiratoria, rpm                */
    float irc;                /* índice de reserva compensatoria, 0..1       */
    uint8_t torniquete_puesto;
} msg_constantes_t;

/* Aviso tal como sale por radio: 20 bytes (ver aviso.c para el formato). */
#define AVISO_BYTES 20
typedef struct { uint8_t trama[AVISO_BYTES]; } msg_aviso_t;

typedef enum { MOTIVO_HEMORRAGIA = 1, MOTIVO_RESPIRATORIO = 2, MOTIVO_SHOCK = 3 } motivo_t;

/* Aviso ya comprobado: la firma cuadra y no es una repetición. */
typedef struct {
    uint16_t soldado;
    uint32_t contador;
    double lat, lon;          /* grados                                      */
    uint8_t gravedad;         /* 0..255                                      */
    uint8_t motivo;           /* motivo_t                                    */
} msg_aviso_valido_t;

typedef struct { uint8_t vetado; } msg_veto_t;

typedef enum { URG_INMEDIATA = 1, URG_URGENTE = 2, URG_DEMORABLE = 3 } urgencia_t;

/* Kit propuesto por el triaje: compartimentos del cofre MARCH (M1..H8). */
#define KIT_MAX 8
typedef struct {
    uint8_t urgencia;         /* urgencia_t                                  */
    uint8_t n;
    char comp[KIT_MAX][3];    /* "M1", "R6", ...                             */
    char motivo[80];
} msg_kit_t;

typedef struct {
    uint8_t inflar;           /* 1 inflar y mantener, 0 desinflar            */
    float objetivo_mmhg;      /* 229 muslo, 140 brazo                        */
} msg_orden_torniquete_t;

typedef struct {
    float t, presion, objetivo;
    uint8_t alarma;           /* bit 0 riesgo de sangrado, bit 1 fuga grave, bit 2 sobrepresión, bit 3 dos horas */
    /* Tiempo real del lazo, para la estación de tierra. El retraso al
     * despertar es desde el mensaje anterior (unos 0,5 s); ciclos y perdidos
     * cuentan desde que arrancó este proceso de control (si HAM lo reinicia,
     * vuelven a cero). Solo los rellena el torniquete de QNX. */
    uint8_t rt_activo;        /* 1 con SCHED_SPORADIC, 0 sin tiempo real     */
    float rt_media_us, rt_max_us;
    uint32_t rt_ciclos, rt_perdidos;
} msg_presion_t;

typedef struct {
    int fase;                 /* fase_t de mision.h                           */
    float t, x_km, alt_m, energia_wh, potencia_w;
} msg_estado_t;

/* Órdenes de vuelo: lo que la misión pide a la Pixhawk. vuelo las traduce a
 * MAVLink (COMMAND_LONG y SET_POSITION_TARGET_GLOBAL_INT). */
typedef enum {
    ORD_ARMAR = 1,            /* comprobaciones y motores listos              */
    ORD_DESPEGAR,             /* vertical con los ventiladores hasta alt_m    */
    ORD_TRANSICION_ALA,       /* de ventiladores a ala, subiendo a alt_m      */
    ORD_IR_A,                 /* en ala hasta lat, lon a alt_m                */
    ORD_ESTACIONARIO,         /* vuelta a ventiladores y estacionario a alt_m */
    ORD_ATERRIZAR,
    ORD_DESARMAR,
    ORD_FUENTE_NAV            /* qué usa la Pixhawk para saber dónde está     */
} orden_vuelo_t;

typedef enum { NAV_GPS = 0, NAV_VISUAL = 1, NAV_INERCIAL = 2 } fuente_nav_t;

typedef struct {
    uint8_t orden;            /* orden_vuelo_t                                */
    double lat, lon;          /* grados (ORD_IR_A)                            */
    float alt_m;              /* sobre la base                                */
    uint8_t fuente;           /* fuente_nav_t (ORD_FUENTE_NAV)                */
} msg_orden_vuelo_t;

/* Telemetría de la Pixhawk (en QNX llega por MAVLink). */
typedef struct {
    float t;
    double lat, lon;          /* posición fusionada de la Pixhawk            */
    float alt_m, vel_ms, energia_wh, potencia_w;
    uint8_t modo;             /* modo_vuelo_t de piezas.h                     */
    uint8_t armado;
    uint8_t en_posicion;      /* 1 si ha llegado a lo que pidió la última orden */
    uint8_t orden;            /* última orden aceptada                        */
} msg_telemetria_t;

/* Lo que ve la navegación: el GPS que da la Pixhawk y la cámara de a bordo. */
typedef struct {
    float t;
    double gps_lat, gps_lon;  uint8_t gps_fix;
    double vis_lat, vis_lon;  uint8_t vis_ok;     /* odometría visual        */
} msg_sensores_nav_t;

typedef struct {
    float t;
    uint8_t fuente;           /* fuente_nav_t                                */
    uint8_t gps_sospechoso;   /* el GPS y la cámara no cuadran: suplantación */
    float incertidumbre_m;    /* cuánto se puede fiar de la posición         */
    float discrepancia_m;     /* GPS frente a cámara                         */
} msg_navegacion_t;

/* Lo que sube del suelo por radio. La radio lo entrega como el mensaje
 * interior (MSG_VETO, MSG_KIT_CONFIRMADO, ...) cuando hay enlace. */
typedef struct {
    uint8_t tipo;             /* tipo_msg_t del mensaje interior             */
    uint8_t vetado;
    uint16_t soldado;         /* MSG_REVOCAR                                 */
    uint32_t nonce;           /* MSG_AUTORIZA_DESINFLAR                      */
    uint8_t mac[8];
    char quien[16];
} msg_subida_t;

typedef struct { uint8_t ok; uint16_t en_cola; float caido_s; float lora_ms; } msg_enlace_t;
typedef struct { uint16_t soldado; } msg_revocar_t;
typedef struct { uint32_t nonce; uint8_t mac[8]; } msg_autoriza_t;

typedef enum { ZONA_NO_SABE = 0, ZONA_PIERNA, ZONA_BRAZO, ZONA_UNION, ZONA_TRONCO } zona_t;
typedef struct { uint8_t que; char texto[96]; } msg_pregunta_t;
typedef struct { uint8_t zona; uint8_t quien; uint8_t confirma_kit; } msg_respuesta_t;  /* quien: 1 herido, 2 compañero */

typedef struct { uint8_t activar; uint16_t soldado; double lat, lon; } msg_busqueda_t;
typedef struct { uint32_t nonce; } msg_baliza_reto_t;
typedef struct { uint16_t soldado; uint32_t nonce; uint8_t mac[8]; float dn, de; } msg_baliza_respuesta_t;

typedef enum { LOC_VERIFICADO = 1, LOC_HUMANITARIO, LOC_NADIE } resultado_loc_t;
typedef struct { uint8_t resultado; uint16_t soldado; double lat, lon; float error_m; } msg_localizado_t;

typedef enum { COFRE_BAJAR = 1, COFRE_SUBIR, COFRE_CORTAR } accion_cofre_t;
typedef enum { CF_RECOGIDO = 0, CF_BAJANDO, CF_ENGANCHADO, CF_EN_SUELO, CF_SUBIENDO, CF_CORTADO } estado_cofre_t;
typedef struct { uint8_t accion; } msg_orden_cofre_t;
typedef struct {
    uint8_t estado;           /* estado_cofre_t                              */
    uint8_t entregado;        /* 1 cuando el cofre ya está en el suelo y suelto */
    uint8_t alarma_temp;      /* plasma fuera de 2..25 °C                    */
    uint8_t fallo;            /* no ha podido bajarlo: lo ha recogido         */
    float cable_m, tension_n, temp_c, golpe_g;
} msg_cofre_t;

typedef struct { float t; char pieza[12]; char texto[100]; } msg_evento_t;
typedef struct { uint16_t codigo; double lat, lon; float alt_m; } msg_iff_t;

/* LiDAR: altímetro láser hacia abajo y escáner para buscar un hueco limpio. */
typedef struct { double lat, lon; } msg_hueco_pedir_t;      /* dónde está el herido  */
typedef enum { HUECO_NADA = 0, HUECO_ENCIMA, HUECO_AL_LADO, HUECO_NINGUNO } hueco_t;
typedef struct {
    float t;
    float agl_m;              /* altura real sobre lo que hay debajo (suelo o ramas) */
    uint8_t agl_ok;           /* el altímetro está midiendo                  */
    uint8_t hueco;            /* hueco_t: resultado de la última búsqueda     */
    double lat, lon;          /* dónde bajar el cofre                        */
    float aparte_m;           /* a cuántos metros del herido queda ese punto  */
    float emision_s;          /* segundos que lleva emitiendo el escáner (905 nm) */
} msg_lidar_t;

typedef struct {
    tipo_msg_t tipo;
    union {
        msg_constantes_t constantes;
        msg_aviso_t aviso;
        msg_aviso_valido_t aviso_valido;
        msg_veto_t veto;
        msg_kit_t kit;
        msg_orden_torniquete_t orden;
        msg_presion_t presion;
        msg_estado_t estado;
        msg_orden_vuelo_t orden_vuelo;
        msg_telemetria_t telemetria;
        msg_sensores_nav_t sensores;
        msg_navegacion_t navegacion;
        msg_subida_t subida;
        msg_enlace_t enlace;
        msg_revocar_t revocar;
        msg_autoriza_t autoriza;
        msg_pregunta_t pregunta;
        msg_respuesta_t respuesta;
        msg_busqueda_t busqueda;
        msg_baliza_reto_t reto;
        msg_baliza_respuesta_t baliza;
        msg_localizado_t localizado;
        msg_orden_cofre_t orden_cofre;
        msg_cofre_t cofre;
        msg_evento_t evento;
        msg_iff_t iff;
        msg_hueco_pedir_t hueco;
        msg_lidar_t lidar;
    } u;
} mensaje_t;

#endif
