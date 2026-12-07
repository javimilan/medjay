/* piezas.h: las piezas del sistema. Cada una será un proceso en QNX. */
#ifndef PIEZAS_H
#define PIEZAS_H

#include "mensajes.h"

/* ---------- aviso: firma y comprobación de la trama de 20 bytes ----------
 * Formato (little-endian):
 *   0-1  id del soldado        2-5  contador (anti-repetición)
 *   6-9  latitud  ×1e7         10-13 longitud ×1e7
 *   14   gravedad 0..255       15   motivo
 *   16-19 HMAC-SHA256 de los bytes 0-15, recortado a 4 bytes
 * 4 bytes de firma bastan para el prototipo (1 entre 4.000 millones de colar
 * una falsa al azar); en el producto se ampliaría.                           */
#define AVISO_SOLDADOS_MAX 64
typedef struct {
    uint8_t clave[32];
    struct { uint16_t id; uint32_t contador; } visto[AVISO_SOLDADOS_MAX];
    int nvisto, aceptados, rechazados_firma, rechazados_repeticion, rechazados_revocado;
    uint16_t revocados[AVISO_SOLDADOS_MAX];
    int nrevocados;
} aviso_t;

void aviso_iniciar(aviso_t *a, const uint8_t clave[32]);
void aviso_construir(uint8_t trama[AVISO_BYTES], const uint8_t clave[32], uint16_t soldado,
                     uint32_t contador, double lat, double lon, uint8_t gravedad, uint8_t motivo);
/* 0 válido, -1 firma incorrecta, -2 repetición, -3 monitor revocado */
int  aviso_verificar(aviso_t *a, const uint8_t trama[AVISO_BYTES], msg_aviso_valido_t *salida);
void aviso_revocar(aviso_t *a, uint16_t soldado);
void aviso_conectar(aviso_t *a);          /* MSG_AVISO y MSG_REVOCAR; publica MSG_AVISO_VALIDO */

/* ---------- monitor: constantes simuladas del soldado ---------- */
typedef enum { ESC_HEMORRAGIA = 0, ESC_NEUMOTORAX, ESC_SHOCK, ESC_FALSA_ALARMA } escenario_t;
typedef struct {
    escenario_t escenario;
    uint16_t id;
    double lat, lon;
    const uint8_t *clave;         /* clave con la que firma (una falsa para probar) */
    float t_herida;               /* cuándo empieza a empeorar                 */
    float t_torniquete;           /* <0 mientras no lo tenga puesto             */
    float p_congelado;            /* deterioro al poner el torniquete           */
    float proximo_envio, t_critico;
    int avisos_enviados, vibrando, cancelado;
    uint32_t contador;
    msg_constantes_t ultimo;
} monitor_t;

void monitor_iniciar(monitor_t *m, escenario_t e, uint16_t id, double lat, double lon, const uint8_t *clave);
void monitor_paso(monitor_t *m, float t);
void monitor_conectar(monitor_t *m);      /* se entera de cuándo le ponen el torniquete */
int  constantes_criticas(const msg_constantes_t *c, uint8_t *motivo);

/* ---------- triaje: reglas MARCH -> kit y urgencia ---------- */
void triaje_evaluar(const msg_constantes_t *c, uint8_t motivo, msg_kit_t *kit);
void triaje_evaluar_zona(const msg_constantes_t *c, uint8_t motivo, uint8_t zona, msg_kit_t *kit);

/* ---------- vuelo: modelo de energía del ala furtiva ---------- */
typedef enum { V_SUELO = 0, V_ESTACIONARIO, V_TRANSICION, V_CRUCERO } modo_vuelo_t;
typedef struct {
    double p_estacionario_w, p_transicion_w, p_crucero_w, v_crucero_ms;
    double energia_util_wh, reserva_wh;
} perfil_t;
extern const perfil_t PERFIL_ALA_FURTIVA;  /* cifras de web/furtivo-ala.html */
typedef struct {
    perfil_t p;
    modo_vuelo_t modo;
    double alt_m, alt_objetivo_m, energia_wh, potencia_w, viento_ms;
} vuelo_t;

void   vuelo_iniciar(vuelo_t *v, const perfil_t *p, double viento_ms);
void   vuelo_paso(vuelo_t *v, double dt);
double vuelo_energia_necesaria(const perfil_t *p, double distancia_m, double viento_ms);

/* ---------- piloto: lo que hace la Pixhawk (órdenes -> vuelo -> telemetría) ---------- */
typedef struct {
    vuelo_t v;
    double base_lat, base_lon, viento_ms;
    double n, e;                  /* posición, m al norte y al este de la base   */
    double obj_n, obj_e;          /* destino de ORD_IR_A                         */
    double vel_ms, t_ult_tm, t;
    double err_n, err_e;          /* lo que cree menos lo de verdad (m)          */
    int armado, ir, en_posicion, ins;
    uint8_t orden, fuente;        /* fuente_nav_t que usa para situarse          */
} piloto_t;

void piloto_iniciar(piloto_t *p, const perfil_t *perfil, double base_lat, double base_lon, double viento_ms);
void piloto_orden(piloto_t *p, const msg_orden_vuelo_t *o);
void piloto_paso(piloto_t *p, double dt);
void piloto_telemetria(const piloto_t *p, double t, msg_telemetria_t *tm);
void piloto_a_local(const piloto_t *p, double lat, double lon, double *n, double *e);
void piloto_a_global(const piloto_t *p, double n, double e, double *lat, double *lon);
void piloto_sensores(const piloto_t *p, double t, msg_sensores_nav_t *s);   /* GPS crudo y cámara */
void piloto_conectar(piloto_t *p);                       /* PC: escucha MSG_ORDEN_VUELO       */
void piloto_avanzar(piloto_t *p, double t, double dt);   /* PC: paso + telemetría a 10 Hz     */

/* ---------- torniquete inflable: planta + control en tiempo real ---------- */
typedef struct {
    /* planta: manguito sobre el muslo */
    double p, fuga, aop;          /* presión real, fuga (1/s), presión de oclusión arterial */
    uint32_t semilla;
    /* control (lazo de 50 Hz) */
    int activo, caido;
    double objetivo, integral, medida, u_bomba, u_valvula;
    double t_inicio, t_caida_hasta, t_bajo_aop;
    uint8_t alarma;
    /* métricas */
    double t_alcanza, t_dentro, t_total, p_min, t_sangrando;
    /* aflojar solo con la firma de un sanitario */
    const uint8_t *clave_medico;
    uint32_t ult_nonce;
    int intentos_aflojar, alarma_aflojar;
} torniquete_t;

void torniquete_iniciar(torniquete_t *k, double aop);
void torniquete_conectar(torniquete_t *k);
int  torniquete_autorizar(torniquete_t *k, const msg_autoriza_t *a);   /* 0 si la firma vale y afloja */
void torniquete_paso(torniquete_t *k, double t, double dt);
/* torniquete_paso = sensor + control + planta + métricas. En QNX van por separado:
 * el proceso torniquete hace el control y el proceso manguito, la planta. */
double torniquete_sensor(torniquete_t *k);
void torniquete_control(torniquete_t *k, double t, double dt, double medida);
void torniquete_planta(torniquete_t *k, double dt);
void torniquete_metricas(torniquete_t *k, double t, double dt);
void torniquete_fuga(torniquete_t *k, double fuga);                 /* p. ej. un pinchazo */
void torniquete_desplazar(torniquete_t *k, double caida, double nueva_aop);
void torniquete_caer_proceso(torniquete_t *k, double t, double duracion);  /* el supervisor lo reinicia */

/* ---------- navegación: GPS, cámara o a estima ---------- */
typedef struct {
    uint8_t fuente;               /* fuente_nav_t                                */
    int sospechoso;               /* GPS suplantado: no se vuelve a fiar         */
    double t_disc, disc, incert, dist_ins, t_tel, t_pub, alt;
} navegacion_t;
void navegacion_iniciar(navegacion_t *n);
void navegacion_conectar(navegacion_t *n);

/* ---------- enlace: radio con el mando ---------- */
#define ENLACE_COLA 16
typedef struct {
    int ok, volando, ncola, entregados, perdidos;
    double t, t_caida, t_pub, t_iff, lora_ms, lat, lon, alt;
    struct { msg_subida_t s; double t; } cola[ENLACE_COLA];
} enlace_t;
double lora_tiempo_aire_ms(int sf, double bw_khz, int cr, int carga, int preambulo, int crc, int cabecera_implicita);
void enlace_iniciar(enlace_t *e);
void enlace_conectar(enlace_t *e);
void enlace_paso(enlace_t *e, double t);

/* ---------- buscador: térmica y baliza UWB ---------- */
typedef struct {
    const uint8_t *clave;
    msg_busqueda_t pedido;
    msg_telemetria_t tel;
    int activo, hecho, hay_tel, termica, vistos, fotogramas;
    uint32_t nonce, semilla;
    double t, t_act, t_foto, t_reto, ter_dn, ter_de;
} buscador_t;
void buscador_iniciar(buscador_t *b, const uint8_t *clave);
void buscador_conectar(buscador_t *b);
void buscador_paso(buscador_t *b, double t);

/* ---------- cofre: cabrestante y registro de la carga ---------- */
typedef struct {
    uint8_t estado;               /* estado_cofre_t                              */
    int bajar, cortar, entregado, enganches, alarma_avisada, fallo, hay_agl;
    double t, t_estado, t_pub, cable, tension, alt, temp, golpe, agl;
} cofre_t;
void cofre_iniciar(cofre_t *c);
void cofre_conectar(cofre_t *c);
void cofre_paso(cofre_t *c, double t, double dt);

/* ---------- lidar: altímetro láser y escáner de huecos ---------- */
#include "lidar.h"
typedef struct {
    lidar_leer_t leer;            /* de dónde salen las medidas (PC: el mundo; QNX: /dev/lidar) */
    void *ctx;
    msg_telemetria_t tel;
    msg_hueco_pedir_t pedido;
    int hay_tel, pedido_pendiente, fase, avisado_roto;
    uint8_t hueco;
    double t, t_pub, emision_s, emision_alt_s, hueco_lat, hueco_lon, aparte;
} lidar_t;
void lidar_iniciar(lidar_t *l, lidar_leer_t leer, void *ctx);
void lidar_conectar(lidar_t *l);
void lidar_paso(lidar_t *l, double t, double dt);

/* ---------- ia: propone el kit y pregunta dónde está la herida ---------- */
typedef struct {
    msg_aviso_valido_t aviso;
    msg_constantes_t ult;
    int hay_aviso, preguntado, fase, propuestas;
    uint8_t zona;
    double t;
} ia_t;
void ia_iniciar(ia_t *a);
void ia_conectar(ia_t *a);
void ia_paso(ia_t *a, double t);

/* ---------- registro: la caja negra ---------- */
#include <stdio.h>
typedef struct { uint8_t hash[32]; uint32_t n; FILE *f; } registro_t;
int  registro_abrir(registro_t *r, const char *ruta);
void registro_apuntar(registro_t *r, double t, const char *pieza, const char *texto);
void registro_conectar(registro_t *r);
void registro_cerrar(registro_t *r);
void registro_huella(const registro_t *r, char hex[65]);
int  registro_verificar(const char *ruta, unsigned *lineas);   /* 0 bien; si no, primera línea mala */

/* ---------- misión: máquina de estados ---------- */
typedef enum {
    F_ESPERA = 0, F_VETO, F_DESPEGUE, F_TRANSICION_IDA, F_CRUCERO_IDA, F_LLEGADA, F_CONFIRMACION,
    F_ENTREGA, F_TRANSICION_VUELTA, F_CRUCERO_VUELTA, F_ATERRIZAJE, F_FIN, F_VETADA, F_RECHAZADA, F__TOTAL
} fase_t;
extern const char *NOMBRE_FASE[F__TOTAL];

#define EVENTOS_MAX 96
typedef enum {
    RES_EN_CURSO = 0, RES_ENTREGADO, RES_VETADA, RES_RECHAZADA, RES_ABORTADA_ENERGIA,
    RES_ABORTADA_NAV, RES_REVOCADA, RES_HUMANITARIO, RES_NO_ENCONTRADO, RES_NO_ENTREGADO, RES__TOTAL
} resultado_t;
extern const char *NOMBRE_RESULTADO[RES__TOTAL];

typedef struct {
    fase_t fase;
    resultado_t resultado;
    double t, t_fase, base_lat, base_lon, distancia_m, viento_ms;
    perfil_t perfil;              /* para planificar: ¿cabe la misión?         */
    msg_telemetria_t tel;         /* lo último que dijo la Pixhawk             */
    msg_navegacion_t nav;
    msg_localizado_t loc;
    msg_cofre_t cofre;
    msg_aviso_valido_t aviso;
    msg_kit_t kit;
    msg_constantes_t ultimas;
    int hay_tel, kit_listo, kit_confirmado, enlace_ok, recolocando, localizado, cofre_pedido, cofre_avisado;
    int hueco_paso;               /* 0 sin pedir, 1 esperando al LiDAR, 2 yendo al hueco, 3 listo */
    double t_hueco;
    msg_lidar_t lidar;
    char confirmado_por[32];
    double t_aviso, t_cofre_suelo, energia_aterrizaje_wh, t_sin_enlace;
    struct { double t; char txt[120]; } ev[EVENTOS_MAX];
    int nev;
} mision_t;

void mision_iniciar(mision_t *m, double base_lat, double base_lon, double viento_ms);
void mision_conectar(mision_t *m);
void mision_paso(mision_t *m, double t, double dt);
void mision_evento(mision_t *m, double t, const char *fmt, ...);
double distancia_m(double lat1, double lon1, double lat2, double lon2);
double mision_distancia_base(const mision_t *m);

#endif
