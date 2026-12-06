/* manguito: hace de hardware del torniquete (ver manguito.h).
 *
 * Integra la física del manguito (torniquete_planta, la misma del PC) a pasos
 * de 1 ms, cada vez que llega un mensaje o cada 200 ms si nadie habla.
 * No lo vigila HAM: en el dron real esto es hardware, no software. */
#include "comun.h"
#include "piezas.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#define PASO_S 0.001

static torniquete_t k;              /* solo se usan la planta y las métricas */
static double t_arranque, t_ult, t_cmd = -1e9;
static float ub, uv;
static int vigilando;
static volatile sig_atomic_t salir;

static void al_senal(int s) { (void)s; salir = 1; }
static float lim01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

static void avanzar(double hasta)
{
    while (t_ult < hasta) {
        double dt = hasta - t_ult;
        if (dt > PASO_S) dt = PASO_S;
        int vig = t_ult - t_cmd > MANGUITO_VIGILANCIA_S;
        if (k.activo && vig && !vigilando)
            registro("El control lleva %.0f ms sin hablar: paro la bomba y cierro la válvula. La presión se mantiene",
                     MANGUITO_VIGILANCIA_S * 1000);
        if (k.activo && !vig && vigilando) registro("El control vuelve a hablar");
        vigilando = vig;
        k.u_bomba = vig ? 0 : ub;
        k.u_valvula = vig ? 0 : uv;
        torniquete_planta(&k, dt);
        torniquete_metricas(&k, t_ult - t_arranque, dt);
        t_ult += dt;
    }
}

static void llenar(manguito_responde_t *r)
{
    memset(r, 0, sizeof *r);
    r->t = (float)(t_ult - t_arranque);
    r->medida = (float)torniquete_sensor(&k);
    r->presion = (float)k.p;
    r->aop = (float)k.aop;
    r->u_bomba = (float)k.u_bomba;
    r->u_valvula = (float)k.u_valvula;
    r->t_alcanza = (float)k.t_alcanza;
    r->pct_dentro = (float)(k.t_total > 0 ? 100 * k.t_dentro / k.t_total : 0);
    r->p_min = (float)(k.p_min < 1e8 ? k.p_min : 0);
    r->t_sangrando = (float)k.t_sangrando;
    r->vigilancia = (uint8_t)vigilando;
    r->activo = (uint8_t)k.activo;
}

int main(void)
{
    comun_iniciar("manguito");
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = al_senal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    torniquete_iniciar(&k, 195.0);          /* oclusión arterial del muslo, como en el PC */
    t_arranque = t_ult = reloj_mono();

    name_attach_t *at = name_attach(NULL, MANGUITO_NOMBRE, 0);
    if (!at) { perror("manguito: name_attach"); return 1; }
    registro("Listo: manguito, bomba, válvula y sensor simulados (oclusión arterial a %.0f mmHg)", k.aop);

    union { cabecera_t cab; struct _pulse pulso; manguito_pide_t pide; } msg;
    double ult_informe = 0;
    while (!salir) {
        uint64_t espera_ns = 200000000ULL;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &espera_ns, NULL);
        rcvid_t rcvid = MsgReceive(at->chid, &msg, sizeof msg, NULL);
        double t = reloj_mono();
        avanzar(t);
        if (k.activo && t - ult_informe >= 1.0) {
            ult_informe = t;
            registro("Presión %5.1f mmHg (objetivo %.0f, oclusión %.0f) · bomba %3.0f %% · válvula %3.0f %%%s",
                     k.p, k.objetivo, k.aop, 100 * k.u_bomba, 100 * k.u_valvula, vigilando ? " · SIN CONTROL" : "");
        }
        if (rcvid == -1) {
            if (errno == ETIMEDOUT || errno == EINTR) continue;
            perror("manguito: MsgReceive");
            break;
        }
        if (rcvid == 0) {
            if (msg.pulso.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulso.scoid);
            continue;
        }
        if (msg.cab.tipo == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }
        if (msg.cab.tipo != MEDJAY_TIPO_MANGUITO) { MsgError(rcvid, ENOSYS); continue; }

        switch (msg.cab.subtipo) {
        case MG_LEER:
        case MG_ESTADO:
            break;
        case MG_ESCRIBIR:
            ub = lim01(msg.pide.u_bomba);
            uv = lim01(msg.pide.u_valvula);
            t_cmd = t;
            if (msg.pide.activo && !k.activo) {
                k.t_inicio = t - t_arranque;
                registro("Empieza a apretar hacia %.0f mmHg", msg.pide.objetivo);
            }
            k.activo = msg.pide.activo;
            k.objetivo = msg.pide.objetivo;
            break;
        case MG_INCIDENCIA:
            if (msg.pide.fuga >= 0) {
                torniquete_fuga(&k, msg.pide.fuga);
                registro("Incidencia: la fuga pasa a %.3f/s", msg.pide.fuga);
            }
            if (msg.pide.caida > 0) {
                torniquete_desplazar(&k, msg.pide.caida, msg.pide.nueva_aop);
                registro("Incidencia: el manguito resbala, cae %.0f mmHg y la oclusión pasa a %.0f", msg.pide.caida, msg.pide.nueva_aop);
            }
            break;
        case MG_SALIR:
            salir = 1;
            break;
        default:
            MsgError(rcvid, EINVAL);
            continue;
        }
        manguito_responde_t r;
        llenar(&r);
        MsgReply(rcvid, EOK, &r, sizeof r);
    }
    if (k.t_alcanza >= 0)
        registro("Fin: llegó a la presión en %.1f s; %.1f %% del tiempo a ±10 mmHg; mínima %.0f mmHg; %.1f s por debajo de la oclusión",
                 k.t_alcanza, k.t_total > 0 ? 100 * k.t_dentro / k.t_total : 0, k.p_min, k.t_sangrando);
    name_detach(at, 0);
    return 0;
}
