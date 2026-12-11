/* estacion: el puente con la estación de tierra (mando y médico).
 *
 *   estacion [dispositivo]      por defecto /dev/ser2
 *
 * Saca por la línea serie, en JSON (una línea por mensaje), lo que pasa en el
 * dron: fase, telemetría, constantes, navegación, enlace, kit, búsqueda,
 * cofre, torniquete y eventos. Es lo que haría el módem de telemetría.
 * Por la misma línea recibe las órdenes de la estación, también en JSON:
 *   {"cmd":"veto"}  {"cmd":"confirmar"}  {"cmd":"revocar","soldado":17}
 *   {"cmd":"aflojar"}   (lo firma aquí la clave del médico de la base)
 * y las sube como MSG_SUBIDA: pasan por la radio del dron, así que si la
 * inhiben, esperan en cola como cualquier otra orden del suelo.
 *
 * Cada segundo saca también el estado de los procesos que vigila HAM (pid,
 * arranques y si está vivo), de la tabla de procesos en memoria compartida,
 * y avisa cuando uno vuelve a arrancar.
 *
 * Pruebas para la demo, solo si medjay se arrancó con -p (MEDJAY_PRUEBAS):
 *   {"cmd":"matar","proc":"ia"}   SIGKILL a un proceso vigilado por HAM
 *   {"cmd":"carga","s":20}        lanza «carga -s 20», que satura la CPU
 * No son órdenes del mando ni pasan por la radio: las hace este proceso
 * dentro de QNX, como la escena en los casos matar-*. Sin -p se ignoran.
 *
 * En QEMU, /dev/ser2 sale por 127.0.0.1:5556; estacion/servidor.py la
 * convierte en una página web en http://127.0.0.1:8080. */
#include "bus.h"
#include "claves.h"
#include "comun.h"
#include "piezas.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

extern char **environ;

static int fd = -1;
static double ult_tel, ult_vit, ult_tq, ult_cofre, ult_sis;
static unsigned enviados, perdidos;
static int pruebas, con_ham;
static pid_t pid_carga = -1;

/* los procesos que vigila HAM (o el lanzador con medjay -s) */
static const char *const VIGILADOS[] = { "torniquete", "vuelo", "radio", "ia", "navegacion" };
#define N_VIGILADOS ((int)(sizeof VIGILADOS / sizeof VIGILADOS[0]))
static unsigned arranques_vistos[N_VIGILADOS];

static void linea(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void linea(const char *fmt, ...)
{
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof b - 3) n = (int)sizeof b - 3;
    b[n++] = '\n';
    if (write(fd, b, (size_t)n) == n) enviados++; else perdidos++;   /* sin nadie al otro lado, se pierde */
}

/* copia un texto escapando lo que rompería el JSON */
static void json_txt(char *dst, size_t n, const char *src)
{
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 2 < n; i++) {
        char c = src[i];
        if (c == '"' || c == '\\') { dst[j++] = '\\'; dst[j++] = c; }
        else if ((unsigned char)c < 0x20) dst[j++] = ' ';
        else dst[j++] = c;
    }
    dst[j] = 0;
}

static void kit_txt(const msg_kit_t *k, char *s, size_t n)
{
    s[0] = 0;
    for (int i = 0; i < k->n; i++) { strncat(s, k->comp[i], n - strlen(s) - 1); if (i < k->n - 1) strncat(s, " ", n - strlen(s) - 1); }
}

static void al_mensaje(const mensaje_t *m, void *ctx)
{
    (void)ctx;
    double t = reloj_sim();
    char a[256], b[256];
    switch (m->tipo) {
    case MSG_ESTADO_MISION: {
        const msg_estado_t *e = &m->u.estado;
        linea("{\"k\":\"estado\",\"t\":%.1f,\"fase\":%d,\"nombre\":\"%s\",\"km\":%.2f,\"alt\":%.1f,\"wh\":%.0f,\"w\":%.0f,\"caso\":\"%s\"}",
              e->t, e->fase, e->fase >= 0 && e->fase < F__TOTAL ? NOMBRE_FASE[e->fase] : "?", e->x_km, e->alt_m, e->energia_wh, e->potencia_w,
              caso ? caso->nombre : "?");
        break; }
    case MSG_TELEMETRIA: {
        if (t - ult_tel < 1.0 * reloj_velocidad() / 2) break;          /* 2 por segundo de verdad */
        ult_tel = t;
        const msg_telemetria_t *tm = &m->u.telemetria;
        linea("{\"k\":\"tel\",\"t\":%.1f,\"lat\":%.6f,\"lon\":%.6f,\"alt\":%.1f,\"v\":%.1f,\"wh\":%.0f,\"w\":%.0f,\"modo\":%u,\"armado\":%u}",
              tm->t, tm->lat, tm->lon, tm->alt_m, tm->vel_ms, tm->energia_wh, tm->potencia_w, tm->modo, tm->armado);
        break; }
    case MSG_CONSTANTES: {
        if (t - ult_vit < 1.0 * reloj_velocidad()) break;
        ult_vit = t;
        const msg_constantes_t *c = &m->u.constantes;
        linea("{\"k\":\"vit\",\"t\":%.1f,\"fc\":%.0f,\"pas\":%.0f,\"spo2\":%.0f,\"fr\":%.0f,\"temp\":%.1f,\"irc\":%.2f,\"fiable\":%u,\"tq\":%u}",
              c->t, c->fc, c->pas, c->spo2, c->fr, c->temp, c->irc, c->spo2_fiable, c->torniquete_puesto);
        break; }
    case MSG_AVISO_VALIDO:
        linea("{\"k\":\"aviso\",\"t\":%.1f,\"soldado\":%u,\"lat\":%.6f,\"lon\":%.6f,\"grav\":%u,\"motivo\":%u}",
              t, m->u.aviso_valido.soldado, m->u.aviso_valido.lat, m->u.aviso_valido.lon, m->u.aviso_valido.gravedad, m->u.aviso_valido.motivo);
        break;
    case MSG_NAVEGACION:
        linea("{\"k\":\"nav\",\"t\":%.1f,\"fuente\":%u,\"sospechoso\":%u,\"inc\":%.0f,\"disc\":%.0f}",
              m->u.navegacion.t, m->u.navegacion.fuente, m->u.navegacion.gps_sospechoso, m->u.navegacion.incertidumbre_m, m->u.navegacion.discrepancia_m);
        break;
    case MSG_ENLACE:
        linea("{\"k\":\"enlace\",\"t\":%.1f,\"ok\":%u,\"cola\":%u,\"caido\":%.0f,\"lora_ms\":%.1f}",
              t, m->u.enlace.ok, m->u.enlace.en_cola, m->u.enlace.caido_s, m->u.enlace.lora_ms);
        break;
    case MSG_KIT_PROPUESTO:
        kit_txt(&m->u.kit, a, sizeof a);
        json_txt(b, sizeof b, m->u.kit.motivo);
        linea("{\"k\":\"kit\",\"t\":%.1f,\"kit\":\"%s\",\"urgencia\":%u,\"motivo\":\"%s\"}", t, a, m->u.kit.urgencia, b);
        break;
    case MSG_LOCALIZADO:
        linea("{\"k\":\"loc\",\"t\":%.1f,\"resultado\":%u,\"lat\":%.6f,\"lon\":%.6f,\"error\":%.0f}",
              t, m->u.localizado.resultado, m->u.localizado.lat, m->u.localizado.lon, m->u.localizado.error_m);
        break;
    case MSG_COFRE: {
        if (t - ult_cofre < 0.5 * reloj_velocidad() && !m->u.cofre.entregado) break;
        ult_cofre = t;
        const msg_cofre_t *c = &m->u.cofre;
        linea("{\"k\":\"cofre\",\"t\":%.1f,\"estado\":%u,\"entregado\":%u,\"cable\":%.1f,\"tension\":%.0f,\"temp\":%.1f,\"alarma_temp\":%u}",
              t, c->estado, c->entregado, c->cable_m, c->tension_n, c->temp_c, c->alarma_temp);
        break; }
    case MSG_PRESION: {
        const msg_presion_t *p = &m->u.presion;
        /* el torniquete publica cada 0,5 s; una ventana con un ciclo tarde no se salta nunca */
        if (reloj_mono() - ult_tq < 0.25 && p->rt_max_us < 20000) break;
        ult_tq = reloj_mono();
        linea("{\"k\":\"tq\",\"t\":%.1f,\"p\":%.1f,\"obj\":%.0f,\"alarma\":%u,\"rt\":%u,\"rm\":%.0f,\"rx\":%.0f,\"cic\":%u,\"pd\":%u}",
              p->t, p->presion, p->objetivo, p->alarma, p->rt_activo, p->rt_media_us, p->rt_max_us,
              (unsigned)p->rt_ciclos, (unsigned)p->rt_perdidos);
        break; }
    case MSG_PREGUNTA:
        json_txt(a, sizeof a, m->u.pregunta.texto);
        linea("{\"k\":\"pregunta\",\"t\":%.1f,\"texto\":\"%s\"}", t, a);
        break;
    case MSG_RESPUESTA:
        linea("{\"k\":\"respuesta\",\"t\":%.1f,\"zona\":%u,\"quien\":%u}", t, m->u.respuesta.zona, m->u.respuesta.quien);
        break;
    case MSG_COFRE_EN_SUELO:
        linea("{\"k\":\"en_suelo\",\"t\":%.1f}", t);
        break;
    case MSG_ORDEN_TORNIQUETE:
        linea("{\"k\":\"torniquete\",\"t\":%.1f,\"inflar\":%u,\"obj\":%.0f}", t, m->u.orden.inflar, m->u.orden.objetivo_mmhg);
        break;
    case MSG_LIDAR:
        linea("{\"k\":\"lidar\",\"t\":%.1f,\"agl\":%.1f,\"agl_ok\":%u,\"hueco\":%u,\"aparte\":%.1f,\"emision\":%.0f}",
              m->u.lidar.t, m->u.lidar.agl_m, m->u.lidar.agl_ok, m->u.lidar.hueco, m->u.lidar.aparte_m, m->u.lidar.emision_s);
        break;
    case MSG_EVENTO:
        json_txt(a, sizeof a, m->u.evento.texto);
        json_txt(b, sizeof b, m->u.evento.pieza);
        linea("{\"k\":\"ev\",\"t\":%.1f,\"pieza\":\"%s\",\"txt\":\"%s\"}", m->u.evento.t, b, a);
        break;
    default: break;
    }
}

/* un evento de la propia estación: a la consola y a la página */
static void ev_estacion(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void ev_estacion(const char *fmt, ...)
{
    char txt[200], esc[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(txt, sizeof txt, fmt, ap);
    va_end(ap);
    registro("%s", txt);
    json_txt(esc, sizeof esc, txt);
    linea("{\"k\":\"ev\",\"t\":%.1f,\"pieza\":\"estacion\",\"txt\":\"%s\"}", reloj_sim(), esc);
}

/* cada segundo: quién está vivo, con qué pid y cuántas veces ha arrancado */
static void sistema(void)
{
    char b[480];
    int n = snprintf(b, sizeof b, "{\"k\":\"sis\",\"t\":%.1f,\"pruebas\":%d,\"ham\":%d,\"carga\":%d,\"p\":[",
                     reloj_sim(), pruebas, con_ham, pid_carga > 0);
    for (int i = 0; i < N_VIGILADOS && n > 0 && n < (int)sizeof b; i++) {
        pid_t p = pid_de(VIGILADOS[i]);
        unsigned a = arranques_de(VIGILADOS[i]);
        int vivo = p > 0 && (kill(p, 0) == 0 || errno == EPERM);
        n += snprintf(b + n, sizeof b - (size_t)n, "%s{\"n\":\"%s\",\"pid\":%d,\"a\":%u,\"vivo\":%d}",
                      i ? "," : "", VIGILADOS[i], (int)p, a, vivo);
        if (arranques_vistos[i] && a > arranques_vistos[i] && vivo)
            ev_estacion("«%s» vuelve a estar en marcha (arranque %u, pid %d)%s", VIGILADOS[i], a, (int)p,
                        con_ham ? " · lo ha levantado HAM" : " · lo ha relanzado medjay");
        if (a) arranques_vistos[i] = a;
    }
    if (n > 0 && n < (int)sizeof b) linea("%s]}", b);
}

static void prueba_matar(const char *l)
{
    const char *q = strstr(l, "\"proc\"");
    for (int i = 0; q && i < N_VIGILADOS; i++) {
        char patron[24];
        snprintf(patron, sizeof patron, "\"%s\"", VIGILADOS[i]);
        if (!strstr(q, patron)) continue;
        pid_t p = pid_de(VIGILADOS[i]);
        if (p > 0 && kill(p, SIGKILL) == 0) ev_estacion("Pruebas: SIGKILL a «%s» (pid %d)", VIGILADOS[i], (int)p);
        else ev_estacion("Pruebas: no puedo matar «%s»: %s", VIGILADOS[i], p > 0 ? strerror(errno) : "no está");
        return;
    }
    ev_estacion("Pruebas: solo se pueden matar torniquete, vuelo, radio, ia y navegacion");
}

static void prueba_carga(const char *l)
{
    if (pid_carga > 0) { ev_estacion("Pruebas: la carga ya está en marcha"); return; }
    const char *q = strstr(l, "\"s\"");
    int s = q && strchr(q, ':') ? atoi(strchr(q, ':') + 1) : 20;
    if (s < 1 || s > 60) s = 20;
    char a0[] = "carga", a1[] = "-s", a2[16];
    snprintf(a2, sizeof a2, "%d", s);
    char *argv[] = { a0, a1, a2, NULL };
    /* el aviso sale antes: en cuanto «carga» gira, este proceso apenas corre */
    ev_estacion("Pruebas: satura la CPU %d s con «carga»", s);
    int e = posix_spawnp(&pid_carga, "carga", NULL, NULL, argv, environ);
    if (e) { pid_carga = -1; ev_estacion("Pruebas: no puedo lanzar «carga»: %s", strerror(e)); }
}

static void subir(uint8_t tipo, uint16_t soldado, uint8_t vetado)
{
    mensaje_t s = { .tipo = MSG_SUBIDA };
    s.u.subida.tipo = tipo;
    s.u.subida.soldado = soldado;
    s.u.subida.vetado = vetado;
    strcpy(s.u.subida.quien, "estacion");
    if (tipo == MSG_AUTORIZA_DESINFLAR) {
        s.u.subida.nonce = (uint32_t)reloj_real();               /* crece siempre: no se puede repetir */
        firma8(CLAVE_MEDICO, "AFLOJAR", s.u.subida.nonce, 0, s.u.subida.mac);
    }
    bus_publicar(&s);
}

static void orden(const char *l)
{
    if (strstr(l, "\"veto\""))        { subir(MSG_VETO, 0, 1); registro("Estación: el mando VETA el despegue"); }
    else if (strstr(l, "\"confirmar\"")) { subir(MSG_KIT_CONFIRMADO, 0, 0); registro("Estación: el médico confirma el kit"); }
    else if (strstr(l, "\"revocar\""))   {
        const char *p = strstr(l, "\"soldado\"");
        int s = p ? atoi(strchr(p, ':') + 1) : 17;
        subir(MSG_REVOCAR, (uint16_t)s, 0);
        registro("Estación: el mando revoca el monitor del soldado %d", s);
    }
    else if (strstr(l, "\"aflojar\""))   { subir(MSG_AUTORIZA_DESINFLAR, 0, 0); registro("Estación: el médico firma la autorización para aflojar el torniquete"); }
    else if (strstr(l, "\"matar\"") || strstr(l, "\"carga\"")) {
        if (!pruebas) ev_estacion("Pruebas apagadas: arranca con «medjay -p» para poder matar procesos y lanzar carga");
        else if (strstr(l, "\"matar\"")) prueba_matar(l);
        else prueba_carga(l);
    }
    else registro("Estación: orden que no entiendo: %.60s", l);
}

int main(int argc, char **argv)
{
    const char *dev = argc > 1 ? argv[1] : "/dev/ser2";
    comun_iniciar("estacion");
    pruebas = getenv("MEDJAY_PRUEBAS") != NULL;
    const char *h = getenv("MEDJAY_HAM");
    con_ham = h && h[0] == '1';
    fd = open(dev, O_RDWR | O_NONBLOCK | O_NOCTTY);
    if (fd == -1) { fprintf(stderr, "estacion: %s: %s\n", dev, strerror(errno)); return 1; }
    struct termios tio;
    if (tcgetattr(fd, &tio) == 0) { cfmakeraw(&tio); cfsetispeed(&tio, B115200); cfsetospeed(&tio, B115200); tcsetattr(fd, TCSANOW, &tio); }
    if (bus_abrir("estacion") != 0) return 1;
    for (int t = 1; t < MSG__TOTAL; t++) bus_suscribir((tipo_msg_t)t, al_mensaje, NULL);
    registro("Puente con la estación de tierra por %s (JSON, 115200 baudios)%s", dev,
             pruebas ? "; pruebas activadas: la estación puede matar procesos vigilados y lanzar carga" : "");
    linea("{\"k\":\"hola\",\"caso\":\"%s\",\"velocidad\":%g}", caso ? caso->nombre : "?", reloj_velocidad());

    char buf[512];
    size_t n = 0;
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        char c;
        while (read(fd, &c, 1) == 1) {
            if (c == '\n' || c == '\r') { if (n) { buf[n] = 0; orden(buf); n = 0; } }
            else if (n < sizeof buf - 1) buf[n++] = c;
        }
        if (pid_carga > 0 && waitpid(pid_carga, NULL, WNOHANG) == pid_carga) {
            pid_carga = -1;
            ev_estacion("Pruebas: fin de la carga");
        }
        if (reloj_mono() - ult_sis >= 1.0) { ult_sis = reloj_mono(); sistema(); }
    }
    if (pid_carga > 0) kill(pid_carga, SIGTERM);       /* que no siga girando sin nadie */
    registro("Fin: %u líneas a la estación, %u perdidas", enviados, perdidos);
    bus_cerrar();
    return 0;
}
