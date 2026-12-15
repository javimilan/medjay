/* torniquete.c: el lazo de control en tiempo real del manguito inflable.
 *
 * Planta (simulada): manguito sobre el muslo con bomba, válvula de escape
 * normalmente cerrada y fugas. Control: PI a 50 Hz sobre la bomba y apertura
 * proporcional de la válvula si se pasa. En QNX este lazo irá en un hilo con
 * SCHED_SPORADIC para tener su tiempo de CPU garantizado aunque haya carga.
 *
 * Seguridad: la válvula está cerrada por defecto, así que si el proceso cae
 * la presión se mantiene (solo baja por la fuga) hasta que HAM lo reinicia. */
#include "piezas.h"
#include "bus.h"
#include "claves.h"
#include "evento.h"
#include <math.h>
#include <string.h>

#define BOMBA_MMHG_S   45.0    /* subida con la bomba a tope y el manguito vacío   */
#define VALVULA_MMHG_S 120.0   /* bajada con la válvula abierta del todo          */
#define P_MAX          300.0   /* nunca por encima (lesión del tejido)            */
#define KP 0.08
#define KI 0.02
#define DOS_HORAS (2 * 3600.0)

static double aleat(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return ((*s >> 8) & 0xFFFF) / 65535.0 - 0.5; }

void torniquete_iniciar(torniquete_t *k, double aop)
{
    memset(k, 0, sizeof *k);
    k->aop = aop; k->fuga = 0.002; k->semilla = 12345; k->p_min = 1e9; k->t_alcanza = -1;
}

/* Inflar lo puede pedir el compañero al ponerlo. Aflojarlo, no: solo con la
 * autorización firmada de un sanitario (torniquete_autorizar). */
static void al_orden(const mensaje_t *m, void *ctx)
{
    torniquete_t *k = ctx;
    if (!m->u.orden.inflar) {
        if (k->activo) { k->intentos_aflojar++; k->alarma_aflojar = 1; }
        return;
    }
    k->activo = 1;
    k->objetivo = m->u.orden.objetivo_mmhg;
    k->integral = 0;
}

int torniquete_autorizar(torniquete_t *k, const msg_autoriza_t *a)
{
    if (!k->clave_medico || a->nonce <= k->ult_nonce || !firma8_ok(k->clave_medico, "AFLOJAR", a->nonce, 0, a->mac)) return -1;
    k->ult_nonce = a->nonce;
    k->activo = 0;
    k->integral = 0;
    return 0;
}

static void al_autoriza(const mensaje_t *m, void *ctx)
{
    torniquete_t *k = ctx;
    if (torniquete_autorizar(k, &m->u.autoriza) == 0)
        evento(0, "torniquete", "Signed authorisation from the medic: loosens the tourniquet");
    else
        evento(0, "torniquete", "Loosen order with a bad or repeated signature: ignored");
}

void torniquete_conectar(torniquete_t *k)
{
    bus_suscribir(MSG_ORDEN_TORNIQUETE, al_orden, k);
    bus_suscribir(MSG_AUTORIZA_DESINFLAR, al_autoriza, k);
}

void torniquete_fuga(torniquete_t *k, double fuga) { k->fuga = fuga; }
void torniquete_desplazar(torniquete_t *k, double caida, double nueva_aop) { k->p -= caida; if (k->p < 0) k->p = 0; k->aop = nueva_aop; }
void torniquete_caer_proceso(torniquete_t *k, double t, double duracion) { k->caido = 1; k->t_caida_hasta = t + duracion; }

double torniquete_sensor(torniquete_t *k)
{
    return k->p + aleat(&k->semilla) * 2.0;                                    /* sensor con ±1 mmHg */
}

/* --- control: lo que corre en QNX. Solo usa la medida, no la presión real --- */
void torniquete_control(torniquete_t *k, double t, double dt, double medida)
{
    if (k->caido && t >= k->t_caida_hasta) { k->caido = 0; k->integral = 0; }   /* HAM lo ha reiniciado */
    k->medida = medida;
    if (!k->activo || k->caido) { k->u_bomba = 0; k->u_valvula = k->activo ? 0 : 1; }
    else {
        if (k->t_inicio == 0) k->t_inicio = t;
        double e = k->objetivo - k->medida;
        k->integral += e * dt;
        if (k->integral > 50) k->integral = 50;
        if (k->integral < -50) k->integral = -50;
        double u = KP * e + KI * k->integral;
        k->u_bomba = u < 0 ? 0 : u > 1 ? 1 : u;
        k->u_valvula = e < -6 ? fmin(1, -(e + 6) * 0.05) : 0;
        if (k->medida > P_MAX) { k->u_bomba = 0; k->u_valvula = 1; }
        /* alarmas */
        k->alarma = 0;
        if (k->t_alcanza >= 0 && k->medida < k->aop + 5) { k->t_bajo_aop += dt; if (k->t_bajo_aop > 2) k->alarma |= 1; } else k->t_bajo_aop = 0;
        if (k->u_bomba >= 0.999 && k->t_alcanza >= 0) k->alarma |= 2;
        if (k->medida > P_MAX) k->alarma |= 4;
        if (t - k->t_inicio > DOS_HORAS) k->alarma |= 8;
        if (k->alarma_aflojar) k->alarma |= 16;            /* alguien intentó aflojarlo sin autorización */
    }
}

/* --- planta: el manguito físico. En QNX la simula el proceso manguito --- */
void torniquete_planta(torniquete_t *k, double dt)
{
    double dp = BOMBA_MMHG_S * k->u_bomba * (1 - k->p / 380.0) - VALVULA_MMHG_S * k->u_valvula * k->p / 300.0 - k->fuga * k->p;
    k->p += dp * dt; if (k->p < 0) k->p = 0;
}

/* --- métricas: miden la presión real, no la que ve el control --- */
void torniquete_metricas(torniquete_t *k, double t, double dt)
{
    if (k->activo) {
        if (k->t_alcanza < 0 && k->p >= k->objetivo - 5) k->t_alcanza = t - k->t_inicio;
        if (k->t_alcanza >= 0) {
            k->t_total += dt;
            if (fabs(k->p - k->objetivo) <= 10) k->t_dentro += dt;
            if (k->p < k->p_min) k->p_min = k->p;
            if (k->p < k->aop) k->t_sangrando += dt;
        }
    }
}

void torniquete_paso(torniquete_t *k, double t, double dt)
{
    double medida = torniquete_sensor(k);
    torniquete_control(k, t, dt, medida);
    torniquete_planta(k, dt);
    torniquete_metricas(k, t, dt);
}
