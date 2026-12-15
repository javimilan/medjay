/* comun.h: lo que comparten los procesos de QNX. */
#ifndef COMUN_H
#define COMUN_H

#include <stdint.h>
#include <pthread.h>
#include <sys/types.h>
#include "manguito.h"

#include "casos.h"
#include "claves.h"
#include "mundo.h"

/* misma base que la simulación del PC (src/sim_mision.c) */
#define BASE_LAT 48.5000
#define BASE_LON 35.0000

/* El caso que se está ejecutando: lo pasa el lanzador en MEDJAY_CASO.
 * NULL en un proceso que ha reiniciado HAM (no le hace falta). */
extern const caso_t *caso;

/* El mundo simulado vive en memoria compartida (/dev/shmem/medjay_mundo):
 * lo crea el lanzador y comun_iniciar hace que `mundo` apunte a él. */
#define MUNDO_SHM "/medjay_mundo"
int mundo_compartido_crear(void);

/* ---- reloj ----
 * Todos los procesos comparten el instante de arranque (T0) y la velocidad de
 * la misión, que el lanzador pasa en MEDJAY_T0_NS y MEDJAY_VELOCIDAD. Así los
 * tiempos de los mensajes cuadran entre procesos. La misión puede ir acelerada
 * (por defecto ×10); el torniquete siempre va en tiempo real. */
void   comun_iniciar(const char *pieza);   /* salida línea a línea, reloj y nombre del registro */
double reloj_mono(void);                    /* s, CLOCK_MONOTONIC */
double reloj_real(void);                    /* s, CLOCK_REALTIME */
double reloj_sim(void);                     /* s de misión: (mono - T0) × velocidad */
double reloj_t0(void);
double reloj_velocidad(void);
void   reloj_fijar(double t0_mono, double velocidad);
void   dormir(double segundos);

/* "[mision      123.4 s] texto": el tiempo es el de la misión */
void registro(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void registro_en(double t, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* Nombre de una pieza tal como se enseña en pantalla (en inglés: «torniquete»
 * da «tourniquet»). Solo para mostrar; el nombre interno no cambia. */
const char *nombre_visible(const char *pieza);

int escenario_por_nombre(const char *nombre);   /* escenario_t, o -1 */

/* ---- estado del torniquete que sobrevive a un reinicio ----
 * Vive en memoria compartida (/dev/shmem/medjay_torniquete). Si el proceso de
 * control se cae y HAM lo reinicia, lo lee y sigue apretando sin soltar. */
#define ESTADO_TQ_SHM   "/medjay_torniquete"
#define ESTADO_TQ_MAGIA 0x4D4A5451u
typedef struct {
    uint32_t magia;
    pid_t    pid;            /* proceso de control en marcha                   */
    uint32_t arranques;      /* 1 = nunca se ha reiniciado                     */
    uint8_t  activo;
    float    objetivo;       /* mmHg                                           */
    double   t_inicio;       /* reloj_real() cuando empezó a apretar           */
    double   t_alcanza;      /* s hasta llegar a la presión; < 0 si aún no     */
    double   t0_mono, velocidad;   /* reloj de la misión, para el registro     */
} estado_tq_t;

estado_tq_t *estado_tq_abrir(int crear);   /* NULL si no existe o falla */

/* ---- tabla de procesos: quién es quién ----
 * Cada proceso apunta su pid al arrancar (lo hace comun_iniciar), también
 * cuando HAM lo reinicia. Así la escena y el lanzador pueden matar o contar
 * reinicios de cualquiera por su nombre. La crea el lanzador. */
#define PIDS_SHM "/medjay_pids"
#define PIDS_MAX 32
typedef struct { char nombre[16]; pid_t pid; uint32_t arranques; } pid_entrada_t;
typedef struct {
    pthread_mutex_t cerrojo;
    pid_entrada_t e[PIDS_MAX];
    double t0_mono, velocidad;     /* reloj de la misión, para los que reinicia HAM */
    char caso[32];
} pids_t;

int      pids_crear(void);                  /* solo el lanzador; 0 bien */
void     pids_fijar(double t0_mono, double velocidad, const char *caso);   /* solo el lanzador */
pid_t    pid_de(const char *nombre);        /* -1 si no está */
unsigned arranques_de(const char *nombre);

/* ---- hablar con el manguito ----
 * *coid empieza en -1; se abre solo y se reabre si el manguito se reinicia. */
int manguito_hablar(int *coid, uint16_t orden, manguito_pide_t *p, manguito_responde_t *r);

#endif
