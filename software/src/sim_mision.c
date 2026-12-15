/* sim_mision.c: simula misiones completas en el PC, en tiempo simulado (rápido).
 *
 *   sim_mision              todos los casos de src/casos.c, con su resumen;
 *                           escribe out/datos.js (gráficas del primer caso) y
 *                           out/caja_negra_<caso>.log
 *   sim_mision <caso>       solo ese caso, con todos sus eventos
 *   sim_mision radio        radio máximo que cabe en la batería
 *
 * Todas las piezas del dron (las mismas que en QNX) van en un programa y se
 * hablan por el bus en memoria. La escena (src/escena.c) hace de mando,
 * médico, compañero y enemigo, y cambia el mundo según el caso. */
#include "bus.h"
#include "casos.h"
#include "claves.h"
#include "escena.h"
#include "mundo.h"
#include "piezas.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define DT 0.02
static const double BASE_LAT = 48.5000, BASE_LON = 35.0000;

/* ---------- registro para las gráficas ---------- */
#define N_VUELO 20000
#define N_TQ 12000
static struct { float t, x, alt, e, pw; int fase; float fc, pas, spo2, irc; } rv[N_VUELO];
static int nrv;
static struct { float t, p, obj, aop; } rt[N_TQ];
static int nrt;

/* ---------- todas las piezas ---------- */
static mision_t m;
static monitor_t mon;
static aviso_t av;
static torniquete_t tq;
static piloto_t pil;
static navegacion_t nav;
static enlace_t enl;
static buscador_t bus_;
static cofre_t cof;
static ia_t ia;
static registro_t caja;
static escena_t esc;
static lidar_t lid;
static int ia_caida_hasta_i;            /* «matar» la IA en el PC: deja de existir unos pasos */
static int a_estima;                    /* navegó a estima con el dron en el aire */

typedef struct {
    double t_aviso, t_cofre, e_aterrizaje;
    char kit[40];
    double tq_alcanza, tq_dentro_pct, tq_min, tq_sangrando;
    int tq, reinicios_ia;
    double error_llegada_m;
} resumen_t;

static void op_fuga(void *ctx, double f) { (void)ctx; torniquete_fuga(&tq, f); }
static void op_resbala(void *ctx, double caida, double aop) { (void)ctx; torniquete_desplazar(&tq, caida, aop); }
static void op_matar(void *ctx, const char *p)
{
    double *t = ctx;
    if (!strcmp(p, "torniquete")) torniquete_caer_proceso(&tq, *t, 0.4);
    else if (!strcmp(p, "ia")) { ia_iniciar(&ia); ia_caida_hasta_i = 50; }   /* HAM la reinicia: vuelve sin memoria */
    /* radio y vuelo: en el PC no hay procesos; el efecto se ve en QNX */
}

static int verbose;
static void op_dice(void *ctx, double t, const char *txt) { (void)ctx; if (verbose) printf("   %7.1f s  [scene] %s\n", t, txt); }

static resumen_t correr(const caso_t *c, int registrar)
{
    static double t;
    resumen_t r;
    memset(&r, 0, sizeof r);
    bus_iniciar();
    mundo_reiniciar();

    double lat = BASE_LAT + c->km * 1000 / 111195.0, lon = BASE_LON;
    aviso_iniciar(&av, CLAVE_EQUIPO);
    monitor_iniciar(&mon, c->escenario, 17, lat, lon, c->clave_falsa ? CLAVE_FALSA : CLAVE_EQUIPO);
    mision_iniciar(&m, BASE_LAT, BASE_LON, c->viento);
    piloto_iniciar(&pil, &PERFIL_ALA_FURTIVA, BASE_LAT, BASE_LON, c->viento);
    navegacion_iniciar(&nav);
    enlace_iniciar(&enl);
    buscador_iniciar(&bus_, CLAVE_EQUIPO);
    cofre_iniciar(&cof);
    lidar_iniciar(&lid, lidar_medir, NULL);
    ia_iniciar(&ia);
    torniquete_iniciar(&tq, 195.0);
    tq.clave_medico = CLAVE_MEDICO;
    escena_ops_t ops = { op_fuga, op_resbala, op_matar, op_dice, &t, { 120, 300, 420 } };
    escena_iniciar(&esc, c, ops, BASE_LAT, BASE_LON);
    char ruta[96];
    snprintf(ruta, sizeof ruta, "out/caja_negra_%s.log", c->nombre);
    registro_abrir(&caja, ruta);

    aviso_conectar(&av); mision_conectar(&m); monitor_conectar(&mon); torniquete_conectar(&tq);
    piloto_conectar(&pil); navegacion_conectar(&nav); enlace_conectar(&enl); buscador_conectar(&bus_);
    cofre_conectar(&cof); lidar_conectar(&lid); ia_conectar(&ia); registro_conectar(&caja); escena_conectar(&esc);

    int ia_suscrita = 1, impresos = 0, fase_pub = -1;
    a_estima = 0;
    double t_estado = -1;
    if (registrar) { nrv = nrt = 0; }
    t = 0;
    for (long i = 0; t < 4 * 3600; i++, t = i * DT) {
        monitor_paso(&mon, (float)t);
        bus_repartir();
        mision_paso(&m, t, DT);
        bus_repartir();
        if ((int)m.fase != fase_pub || t - t_estado >= 0.5) {        /* la misión publica su estado, como en QNX */
            mensaje_t e = { .tipo = MSG_ESTADO_MISION };
            e.u.estado.fase = m.fase; e.u.estado.t = (float)t;
            bus_publicar(&e);
            fase_pub = m.fase; t_estado = t;
        }
        piloto_avanzar(&pil, t, DT);
        enlace_paso(&enl, t);
        buscador_paso(&bus_, t);
        cofre_paso(&cof, t, DT);
        lidar_paso(&lid, t, DT);
        if (ia_caida_hasta_i > 0) { if (--ia_caida_hasta_i == 0) r.reinicios_ia++; }
        else ia_paso(&ia, t);
        (void)ia_suscrita;
        escena_paso(&esc, t, t);
        if (nav.fuente == NAV_INERCIAL && m.fase >= F_CRUCERO_IDA && m.fase <= F_CRUCERO_VUELTA) a_estima = 1;
        torniquete_paso(&tq, t, DT);
        bus_repartir();

        if (verbose) for (; impresos < m.nev; impresos++) printf("   %7.1f s  %s\n", m.ev[impresos].t, m.ev[impresos].txt);

        if (registrar && i % 50 == 0 && nrv < N_VUELO) {         /* 1 Hz */
            rv[nrv].t = (float)t; rv[nrv].x = (float)(pil.n / 1000); rv[nrv].alt = (float)pil.v.alt_m;
            rv[nrv].e = (float)pil.v.energia_wh; rv[nrv].pw = (float)(m.fase == F_ESPERA || m.fase >= F_FIN ? 0 : pil.v.potencia_w);
            rv[nrv].fase = m.fase; rv[nrv].fc = mon.ultimo.fc; rv[nrv].pas = mon.ultimo.pas; rv[nrv].spo2 = mon.ultimo.spo2; rv[nrv].irc = mon.ultimo.irc; nrv++;
        }
        if (registrar && esc.t_manguito >= 0 && i % 5 == 0 && nrt < N_TQ && t - esc.t_manguito < 900) {
            rt[nrt].t = (float)(t - esc.t_manguito); rt[nrt].p = (float)tq.p; rt[nrt].obj = (float)tq.objetivo; rt[nrt].aop = (float)tq.aop; nrt++;
        }
        if (escena_terminada(&esc, t, t, 900)) break;
    }
    registro_cerrar(&caja);

    r.t_aviso = m.t_aviso;
    r.t_cofre = m.t_cofre_suelo > 0 ? m.t_cofre_suelo - m.t_aviso : -1;
    r.e_aterrizaje = m.fase == F_FIN ? m.energia_aterrizaje_wh : -1;
    for (int k = 0; k < m.kit.n; k++) { strcat(r.kit, m.kit.comp[k]); if (k < m.kit.n - 1) strcat(r.kit, " "); }
    if (m.cofre_avisado) {
        double dn = (mundo->herido_lat - mundo->dron_lat) * 111195.0;   /* el dron ya se ha ido: usar la posición de entrega */
        (void)dn;
    }
    if (esc.t_manguito >= 0) {
        r.tq = 1; r.tq_alcanza = tq.t_alcanza; r.tq_dentro_pct = tq.t_total > 0 ? 100 * tq.t_dentro / tq.t_total : 0;
        r.tq_min = tq.p_min; r.tq_sangrando = tq.t_sangrando;
    }
    return r;
}

static void escribir_datos(const caso_t *c, const resumen_t *r)
{
    FILE *f = fopen("out/datos.js", "w");
    if (!f) { fprintf(stderr, "Cannot write out/datos.js (does the out folder exist?)\n"); return; }
    fprintf(f, "window.SIM = {\n  caso: \"%s\",\n  resumen: {resultado: \"%s\", cofre_s: %.0f, energia_wh: %.0f, util_wh: %.0f, reserva_wh: %.0f, kit: \"%s\", tq_alcanza_s: %.1f, tq_dentro_pct: %.1f, tq_min: %.0f, tq_sangrando_s: %.1f},\n",
            c->descripcion, NOMBRE_RESULTADO[m.resultado], r->t_cofre, r->e_aterrizaje, PERFIL_ALA_FURTIVA.energia_util_wh, PERFIL_ALA_FURTIVA.reserva_wh, r->kit, r->tq_alcanza, r->tq_dentro_pct, r->tq_min, r->tq_sangrando);
    fprintf(f, "  fases: [");
    for (int i = 0; i < F__TOTAL; i++) fprintf(f, "\"%s\"%s", NOMBRE_FASE[i], i < F__TOTAL - 1 ? "," : "");
    fprintf(f, "],\n  eventos: [\n");
    for (int i = 0; i < m.nev; i++) fprintf(f, "    [%.1f, \"%s\"],\n", m.ev[i].t, m.ev[i].txt);
    fprintf(f, "  ],\n  vuelo: [\n");
    for (int i = 0; i < nrv; i++) fprintf(f, "    [%.0f,%.3f,%.1f,%.1f,%.0f,%d,%.1f,%.1f,%.1f,%.3f],\n", rv[i].t, rv[i].x, rv[i].alt, rv[i].e, rv[i].pw, rv[i].fase, rv[i].fc, rv[i].pas, rv[i].spo2, rv[i].irc);
    fprintf(f, "  ],\n  torniquete: [\n");
    for (int i = 0; i < nrt; i++) fprintf(f, "    [%.1f,%.1f,%.0f,%.0f],\n", rt[i].t, rt[i].p, rt[i].obj, rt[i].aop);
    fprintf(f, "  ]\n};\n");
    fclose(f);
}

static double radio_maximo(double viento)
{
    double lo = 1, hi = 150;
    for (int k = 0; k < 30; k++) {
        double mid = (lo + hi) / 2;
        if (vuelo_energia_necesaria(&PERFIL_ALA_FURTIVA, mid * 1000, viento) <= PERFIL_ALA_FURTIVA.energia_util_wh) lo = mid; else hi = mid;
    }
    return lo;
}

/* lo más llamativo del caso, para la última columna */
static void notas(const resumen_t *r, char *s, size_t n)
{
    s[0] = 0;
    char b[96];
    if (av.rechazados_firma) { snprintf(b, sizeof b, "bad signature rejected; "); strncat(s, b, n - strlen(s) - 1); }
    if (av.rechazados_repeticion) { snprintf(b, sizeof b, "replay rejected; "); strncat(s, b, n - strlen(s) - 1); }
    if (mon.cancelado) strncat(s, "cancelled during vibration; ", n - strlen(s) - 1);
    if (nav.sospechoso) { snprintf(b, sizeof b, "fake GPS detected, switches to visual; "); strncat(s, b, n - strlen(s) - 1); }
    if (a_estima) strncat(s, "dead reckoning; ", n - strlen(s) - 1);
    if (enl.t_caida > 0) strncat(s, "radio jammed; ", n - strlen(s) - 1);
    if (m.localizado) { snprintf(b, sizeof b, "%s %.0f m; ", m.loc.resultado == LOC_VERIFICADO ? "UWB beacon," : m.loc.resultado == LOC_HUMANITARIO ? "thermal, no beacon," : "nobody,", m.loc.error_m); strncat(s, b, n - strlen(s) - 1); }
    if (lid.hueco == HUECO_AL_LADO) { snprintf(b, sizeof b, "LiDAR: branches above, lowers %.0f m away; ", lid.aparte); strncat(s, b, n - strlen(s) - 1); }
    if (lid.avisado_roto) strncat(s, "LiDAR broken; ", n - strlen(s) - 1);
    if (cof.golpe > 0 && cof.golpe < 1) { snprintf(b, sizeof b, "kit touches down at %.1f m/s; ", cof.golpe); strncat(s, b, n - strlen(s) - 1); }
    if (cof.enganches) { snprintf(b, sizeof b, "cable snagged %d times; ", cof.enganches); strncat(s, b, n - strlen(s) - 1); }
    if (m.kit_confirmado) { snprintf(b, sizeof b, "confirmed by %s; ", m.confirmado_por); strncat(s, b, n - strlen(s) - 1); }
    else if (m.fase >= F_ENTREGA && m.cofre_pedido) strncat(s, "nobody confirms: goes ahead; ", n - strlen(s) - 1);
    if (r->reinicios_ia) strncat(s, "AI restarted; ", n - strlen(s) - 1);
    size_t l = strlen(s);
    if (l >= 2) s[l - 2] = 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "radio") == 0) {
        for (double w = 0; w <= 15; w += 5) printf("Wind %2.0f m/s: max radius %.1f km\n", w, radio_maximo(w));
        return 0;
    }
    const caso_t *solo = argc > 1 ? caso_por_nombre(argv[1]) : NULL;
    if (argc > 1 && !solo) {
        fprintf(stderr, "No case called '%s'. Cases:\n", argv[1]);
        for (int i = 0; i < N_CASOS; i++)
            fprintf(stderr, "  %-14s %s%s%s%s\n", CASOS[i].nombre, CASOS[i].descripcion,
                    CASOS[i].alias ? " (also: " : "", CASOS[i].alias ? CASOS[i].alias : "", CASOS[i].alias ? ")" : "");
        return 2;
    }
    if (solo) {
        verbose = 1;
        printf("\n%s\n", solo->descripcion);
        resumen_t r = correr(solo, 1);
        char nt[200]; notas(&r, nt, sizeof nt);
        printf("\nResult: %s · battery at landing %.0f Wh · %s\n", NOMBRE_RESULTADO[m.resultado], r.e_aterrizaje, nt);
        if (r.tq) printf("Tourniquet: %.1f s to reach pressure; %.1f %% within ±10 mmHg; min %.0f mmHg; %.1f s below occlusion\n",
                         r.tq_alcanza, r.tq_dentro_pct, r.tq_min, r.tq_sangrando);
        char h[65]; registro_huella(&caja, h);
        printf("Black box: out/caja_negra_%s.log, %u lines, hash %.16s…\n\n", solo->nombre, caja.n, h);
        return 0;
    }

    printf("\nMEDJAY 2.0 SIMULATION · stealth flying wing · usable energy 1887 Wh, reserve 377 Wh\n");
    printf("%-14s %-27s %8s %13s %-24s %s\n", "Case", "Result", "Kit down", "Battery", "Kit", "Notes");
    printf("%-14s %-27s %8s %13s %-24s %s\n", "", "", "(min)", "at landing", "", "");
    for (int i = 0; i < N_CASOS; i++) {
        resumen_t r = correr(&CASOS[i], i == 0);
        char cofre[16] = "-", bat[24] = "-", nt[200];
        if (r.t_cofre >= 0) snprintf(cofre, sizeof cofre, "%.1f", r.t_cofre / 60);
        if (r.e_aterrizaje >= 0) snprintf(bat, sizeof bat, "%.0f Wh (%.0f%%)", r.e_aterrizaje, 100 * r.e_aterrizaje / PERFIL_ALA_FURTIVA.energia_util_wh);
        notas(&r, nt, sizeof nt);
        printf("%-14s %-27s %8s %13s %-24s %s\n", CASOS[i].nombre, m.fase == F_ESPERA ? "no alert" : NOMBRE_RESULTADO[m.resultado], cofre, bat,
               r.kit[0] && m.fase >= F_CONFIRMACION ? r.kit : "-", nt);
        if (i == 0) {
            escribir_datos(&CASOS[i], &r);
            printf("%-14s Tourniquet: reaches 229 mmHg in %.1f s; %.1f %% within ±10 mmHg; min %.0f mmHg; %.1f s below occlusion\n",
                   "", r.tq_alcanza, r.tq_dentro_pct, r.tq_min, r.tq_sangrando);
        }
    }
    printf("\nMax radius with a 20 %% reserve: %.1f km without wind, %.1f km with 10 m/s.\n", radio_maximo(0), radio_maximo(10));
    printf("20-byte LoRa alert (SF7, 125 kHz): %.1f ms on air.\n", lora_tiempo_aire_ms(7, 125, 1, 20, 8, 1, 0));
    printf("Events for each case: sim_mision <case>. Black boxes in out/. Charts for the first case: ver/ver.html.\n\n");
    return 0;
}
