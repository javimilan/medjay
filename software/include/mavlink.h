/* mavlink.h: MAVLink v2, lo justo para hablar con una Pixhawk con PX4.
 *
 * Implementación propia y pequeña (sin la librería generada) de los mensajes
 * que usamos. Las tramas se comprueban contra pymavlink en las pruebas.
 *
 *   Ordenador de a bordo (QNX)  ->  Pixhawk:  HEARTBEAT, COMMAND_LONG,
 *                                            SET_POSITION_TARGET_GLOBAL_INT,
 *                                            VISION_POSITION_ESTIMATE
 *   Pixhawk  ->  ordenador de a bordo:       HEARTBEAT, COMMAND_ACK,
 *                                            GLOBAL_POSITION_INT, GPS_RAW_INT,
 *                                            BATTERY_STATUS, EXTENDED_SYS_STATE */
#ifndef MAVLINK_H
#define MAVLINK_H

#include <stddef.h>
#include <stdint.h>
#include "mensajes.h"

/* identificadores de mensaje (common.xml) */
#define MAV_HEARTBEAT                   0
#define MAV_GPS_RAW_INT                 24
#define MAV_GLOBAL_POSITION_INT         33
#define MAV_COMMAND_LONG                76
#define MAV_COMMAND_ACK                 77
#define MAV_SET_POSITION_TARGET_GLOBAL_INT 86
#define MAV_VISION_POSITION_ESTIMATE    102
#define MAV_BATTERY_STATUS              147
#define MAV_EXTENDED_SYS_STATE          245

/* comandos (MAV_CMD) */
#define MAV_CMD_NAV_LAND                21
#define MAV_CMD_NAV_VTOL_TAKEOFF        84
#define MAV_CMD_NAV_VTOL_LAND           85
#define MAV_CMD_DO_CHANGE_ALTITUDE      186
#define MAV_CMD_COMPONENT_ARM_DISARM    400
#define MAV_CMD_DO_VTOL_TRANSITION      3000
#define MAV_CMD_USER_1                  31010   /* lo usamos para decir con qué se sitúa (GPS, visual, a estima) */

#define MAV_VTOL_STATE_TRANSITION_TO_FW 1
#define MAV_VTOL_STATE_MC               3
#define MAV_VTOL_STATE_FW               4
#define MAV_LANDED_STATE_ON_GROUND      1
#define MAV_LANDED_STATE_IN_AIR         2

#define MAV_TYPE_VTOL_FIXEDROTOR        22   /* ventiladores para subir y hélice para avanzar */
#define MAV_TYPE_ONBOARD_CONTROLLER     18
#define MAV_AUTOPILOT_PX4               12
#define MAV_AUTOPILOT_INVALID           8
#define MAV_MODE_FLAG_SAFETY_ARMED      128
#define MAV_RESULT_ACCEPTED             0
#define MAV_RESULT_DENIED               2
#define MAV_FRAME_GLOBAL_RELATIVE_ALT_INT 6

#define MAV_SYS_PIXHAWK   1
#define MAV_COMP_PIXHAWK  1
#define MAV_SYS_QNX       1
#define MAV_COMP_QNX      191   /* MAV_COMP_ID_ONBOARD_COMPUTER */

#define MAV_TRAMA_MAX     (10 + 255 + 2)
#define MAV_CARGA_MAX     255

/* ---- tramas ---- */
uint16_t mav_crc(const uint8_t *b, size_t n, uint16_t crc);
int  mav_crc_extra(uint32_t msgid, uint8_t *extra, uint8_t *largo_max);   /* 0 si lo conocemos */
/* Empaqueta en `trama` (MAV_TRAMA_MAX bytes) y devuelve su longitud.
 * Quita los ceros del final de la carga, como manda MAVLink 2. */
size_t mav_empaquetar(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp,
                      uint32_t msgid, const uint8_t *carga, uint8_t largo);

typedef struct {
    uint8_t b[MAV_TRAMA_MAX + 13];
    size_t n;
    uint32_t buenas, malas, desconocidas;
} mav_lector_t;

typedef struct {
    uint32_t msgid;
    uint8_t sys, comp, seq;
    uint8_t carga[MAV_CARGA_MAX];   /* rellena con ceros hasta la longitud completa */
} mav_msg_t;

/* Mete un byte. Devuelve 1 cuando hay un mensaje completo y con el CRC bueno. */
int mav_leer_byte(mav_lector_t *l, uint8_t c, mav_msg_t *m);

/* ---- mensajes ---- */
typedef struct { uint32_t custom_mode; uint8_t type, autopilot, base_mode, system_status; } mav_heartbeat_t;
typedef struct { float p[7]; uint16_t command; uint8_t target_system, target_component, confirmation; } mav_command_long_t;
typedef struct { uint16_t command; uint8_t result; } mav_command_ack_t;
typedef struct { uint32_t time_boot_ms; int32_t lat, lon; float alt; uint16_t type_mask; uint8_t frame; } mav_objetivo_t;
typedef struct { uint32_t time_boot_ms; int32_t lat, lon, alt, relative_alt; int16_t vx, vy, vz; uint16_t hdg; } mav_posicion_t;
typedef struct { uint64_t time_usec; int32_t lat, lon, alt; uint16_t eph, epv, vel, cog; uint8_t fix_type, satellites; } mav_gps_t;
typedef struct { int32_t current_consumed, energy_consumed; int16_t current_battery; uint16_t voltage0; int8_t remaining; } mav_bateria_t;
typedef struct { uint8_t vtol_state, landed_state; } mav_estado_ext_t;
typedef struct { uint64_t usec; float x, y, z; } mav_vision_t;

size_t mav_heartbeat(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_heartbeat_t *h);
size_t mav_command_long(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_command_long_t *c);
size_t mav_command_ack(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_command_ack_t *a);
size_t mav_objetivo(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_objetivo_t *o);
size_t mav_posicion(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_posicion_t *p);
size_t mav_gps(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_gps_t *g);
size_t mav_bateria(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_bateria_t *b);
size_t mav_estado_ext(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_estado_ext_t *e);
size_t mav_vision(uint8_t *trama, uint8_t seq, uint8_t sys, uint8_t comp, const mav_vision_t *v);

void mav_leer_heartbeat(const mav_msg_t *m, mav_heartbeat_t *h);
void mav_leer_command_long(const mav_msg_t *m, mav_command_long_t *c);
void mav_leer_command_ack(const mav_msg_t *m, mav_command_ack_t *a);
void mav_leer_objetivo(const mav_msg_t *m, mav_objetivo_t *o);
void mav_leer_posicion(const mav_msg_t *m, mav_posicion_t *p);
void mav_leer_gps(const mav_msg_t *m, mav_gps_t *g);
void mav_leer_bateria(const mav_msg_t *m, mav_bateria_t *b);
void mav_leer_estado_ext(const mav_msg_t *m, mav_estado_ext_t *e);
void mav_leer_vision(const mav_msg_t *m, mav_vision_t *v);

/* ---- traducción entre nuestras órdenes y MAVLink ----
 * Una orden de vuelo son 1 o 2 tramas (p. ej. transición + cambio de altura).
 * Devuelve cuántos bytes ha escrito en `salida` (hasta 2 tramas). */
size_t mav_desde_orden(uint8_t *salida, uint8_t *seq, const msg_orden_vuelo_t *o);
/* Lo que la Pixhawk entiende de una trama que le llega: 1 si es una orden. */
int mav_a_orden(const mav_msg_t *m, msg_orden_vuelo_t *o, uint16_t *comando);

#endif
