/* pruebas.c: comprobaciones automáticas. `make prueba` las ejecuta. */
#include "bus.h"
#include "piezas.h"
#include "sha256.h"
#include "mavlink.h"
#include "mundo.h"
#include "claves.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fallos, pasadas;
#define COMPRUEBA(cond, txt) do { if (cond) { pasadas++; printf("  ok    %s\n", txt); } else { fallos++; printf("  FAIL  %s\n", txt); } } while (0)

/* para escuchar lo que publica una pieza */
static mensaje_t ultimo[MSG__TOTAL];
static int cuenta[MSG__TOTAL];
static void oir(const mensaje_t *m, void *ctx) { (void)ctx; ultimo[m->tipo] = *m; cuenta[m->tipo]++; }
static void oir_todo(void) { memset(cuenta, 0, sizeof cuenta); for (int t = 1; t < MSG__TOTAL; t++) bus_suscribir((tipo_msg_t)t, oir, NULL); }

static int tiene(const msg_kit_t *k, const char *c) { for (int i = 0; i < k->n; i++) if (!strcmp(k->comp[i], c)) return 1; return 0; }

static void pruebas_nuevas(void)
{
    printf("Navigation under electronic warfare\n");
    bus_iniciar(); oir_todo(); mundo_reiniciar();
    static navegacion_t nv; navegacion_iniciar(&nv); navegacion_conectar(&nv);
    mensaje_t s = { .tipo = MSG_SENSORES_NAV };
    s.u.sensores.gps_fix = 1; s.u.sensores.vis_ok = 1;
    for (int i = 0; i < 50; i++) {                       /* el GPS se va 100 m al este durante 5 s */
        s.u.sensores.t = (float)(i * 0.1);
        s.u.sensores.gps_lat = 48.6; s.u.sensores.gps_lon = 35.0 + 100 / (111195.0 * 0.66);
        s.u.sensores.vis_lat = 48.6; s.u.sensores.vis_lon = 35.0;
        bus_publicar(&s); bus_repartir();
    }
    COMPRUEBA(nv.sospechoso && nv.fuente == NAV_VISUAL && cuenta[MSG_ORDEN_VUELO] && ultimo[MSG_ORDEN_VUELO].u.orden_vuelo.orden == ORD_FUENTE_NAV,
              "GPS and camera 100 m apart for 3 s: GPS spoofed, switches to visual and tells the Pixhawk");
    mensaje_t tl = { .tipo = MSG_TELEMETRIA }; tl.u.telemetria.alt_m = 120; tl.u.telemetria.t = 9; bus_publicar(&tl);
    s.u.sensores.gps_fix = 0; s.u.sensores.vis_ok = 0; s.u.sensores.t = 10; bus_publicar(&s); bus_repartir();
    COMPRUEBA(nv.fuente == NAV_INERCIAL, "no GPS or camera: dead reckoning");

    printf("Radio: jamming and queue\n");
    COMPRUEBA(fabs(lora_tiempo_aire_ms(7, 125, 1, 20, 8, 1, 0) - 56.6) < 0.5, "the 20-byte alert is 57 ms on air (SF7, 125 kHz)");
    bus_iniciar(); oir_todo(); mundo_reiniciar();
    static enlace_t en; enlace_iniciar(&en); enlace_conectar(&en);
    mundo->radio_inhibida = 1; enlace_paso(&en, 1);
    mensaje_t sb = { .tipo = MSG_SUBIDA }; sb.u.subida.tipo = MSG_KIT_CONFIRMADO;
    bus_publicar(&sb); bus_repartir();
    COMPRUEBA(en.ncola == 1 && cuenta[MSG_KIT_CONFIRMADO] == 0, "with no link, the medic's confirmation waits in the queue");
    mundo->radio_inhibida = 0; enlace_paso(&en, 30); bus_repartir();
    COMPRUEBA(cuenta[MSG_KIT_CONFIRMADO] == 1 && en.ncola == 0, "when the link comes back it is delivered");

    printf("Final search: UWB beacon\n");
    uint8_t mac[8];
    firma8(CLAVE_EQUIPO, "UWB", 1234, 17, mac);
    COMPRUEBA(firma8_ok(CLAVE_EQUIPO, "UWB", 1234, 17, mac), "the beacon reply to the current challenge is valid");
    COMPRUEBA(!firma8_ok(CLAVE_EQUIPO, "UWB", 1235, 17, mac), "the same reply is not valid for another challenge (one-time)");
    COMPRUEBA(!firma8_ok(CLAVE_FALSA, "UWB", 1234, 17, mac), "a beacon with another key is not valid");

    printf("Kit box and winch\n");
    bus_iniciar(); oir_todo(); mundo_reiniciar();
    mundo->dron_alt = 20; mundo->herido_lat = mundo->dron_lat = 48.6; mundo->herido_lon = mundo->dron_lon = 35.0;
    static cofre_t cf; cofre_iniciar(&cf); cofre_conectar(&cf); cf.alt = 20;
    mensaje_t oc = { .tipo = MSG_ORDEN_COFRE }; oc.u.orden_cofre.accion = COFRE_BAJAR; bus_publicar(&oc); bus_repartir();
    double tc = 0;
    for (; tc < 200 && !cf.entregado; tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.entregado && tc > 39 && tc < 44, "lowers 20 m at 0.5 m/s and releases the kit when it feels the ground");
    for (; tc < 300 && cf.estado != CF_RECOGIDO; tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.estado == CF_RECOGIDO && cf.cable == 0, "reels in the cable");
    mundo->enganche = 1; cofre_iniciar(&cf); cf.alt = 20; cf.bajar = 1;
    for (tc = 0; tc < 300 && !cf.entregado; tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.enganches == 2 && cf.entregado, "if the cable snags, it climbs and tries again");

    printf("LiDAR\n");
    mundo_reiniciar();
    mundo->dron_alt = 20; mundo->herido_lat = mundo->dron_lat = 48.6; mundo->herido_lon = mundo->dron_lon = 35.0;
    lidar_muestra_t lm;
    mundo->suelo_herido = -1.5f;
    COMPRUEBA(lidar_medir(NULL, 0, &lm) == 0 && lm.agl_ok && fabsf(lm.agl_m - 21.5f) < 0.01f, "in a 1.5 m ditch it measures 21.5 m, not 20");
    mundo->suelo_herido = 0;
    mundo->nobst = 1; mundo->obst[0].lat = 48.6 - 1 / 111195.0; mundo->obst[0].lon = 35.0; mundo->obst[0].radio = 5; mundo->obst[0].altura = 12;
    COMPRUEBA(lidar_medir(NULL, 0, &lm) == 0 && fabsf(lm.agl_m - 8) < 0.01f, "under a 12 m tree, the altimeter sees the branches at 8 m");
    bus_iniciar(); oir_todo();
    static lidar_t ld; lidar_iniciar(&ld, lidar_medir, NULL); lidar_conectar(&ld);
    mensaje_t tlm = { .tipo = MSG_TELEMETRIA }; tlm.u.telemetria.lat = 48.6; tlm.u.telemetria.lon = 35.0; tlm.u.telemetria.alt_m = 20;
    mensaje_t est = { .tipo = MSG_ESTADO_MISION }; est.u.estado.fase = F_LLEGADA;
    mensaje_t hp = { .tipo = MSG_HUECO_PEDIR }; hp.u.hueco.lat = 48.6; hp.u.hueco.lon = 35.0;
    bus_publicar(&tlm); bus_publicar(&est); bus_publicar(&hp); bus_repartir();
    lidar_paso(&ld, 1, 0.02); bus_repartir();
    COMPRUEBA(ld.hueco == HUECO_AL_LADO && ld.aparte > 5 && ld.aparte <= 8 && cuenta[MSG_LIDAR],
              "with branches above the casualty it finds a clear gap within 8 m");
    COMPRUEBA(ld.emision_s > 0 && ld.emision_s < 5, "the 905 nm scanner only emits for a few seconds");
    mundo->nobst = 0; bus_publicar(&hp); bus_repartir(); lidar_paso(&ld, 2, 0.02);
    COMPRUEBA(ld.hueco == HUECO_ENCIMA, "with nothing above, it lowers the kit where it is");
    mundo->lidar_roto = 1;
    COMPRUEBA(lidar_medir(NULL, 1, &lm) == -1, "a broken LiDAR gives no made-up readings");
    mundo->lidar_roto = 0;
    mundo->nobst = 1; cofre_iniciar(&cf); cf.alt = 20; cf.bajar = 1; mundo->enganche = 0;
    for (tc = 0; tc < 400 && !(cf.fallo && cf.estado == CF_RECOGIDO); tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.fallo && !cf.entregado && cf.enganches == 3, "under the branches, at the third snag it reels the kit back in and gives up");

    printf("Triage by where the wound is\n");
    msg_constantes_t c = { .fc = 135, .pas = 85, .spo2 = 95, .fr = 25, .irc = 0.3f, .spo2_fiable = 1 };
    msg_kit_t k;
    triaje_evaluar_zona(&c, MOTIVO_HEMORRAGIA, ZONA_PIERNA, &k);
    COMPRUEBA(tiene(&k, "M1") && tiene(&k, "M2"), "in the leg: tourniquets");
    triaje_evaluar_zona(&c, MOTIVO_HEMORRAGIA, ZONA_UNION, &k);
    COMPRUEBA(!tiene(&k, "M1") && tiene(&k, "M3") && tiene(&k, "C7"), "in the groin: hemostatic gauze and plasma, no tourniquet");
    triaje_evaluar_zona(&c, MOTIVO_HEMORRAGIA, ZONA_TRONCO, &k);
    COMPRUEBA(!tiene(&k, "M1") && !tiene(&k, "M3") && tiene(&k, "C7"), "in the torso: plasma, nothing to compress");

    printf("Monitor: combining signals\n");
    msg_constantes_t mov = { .fc = 140, .pas = 130, .spo2 = 86, .fr = 28, .irc = 0.85f, .movimiento = 0.9f, .spo2_fiable = 0 };
    COMPRUEBA(!constantes_criticas(&mov, NULL), "low saturation while running (unreliable) does not raise an alert on its own");
    mov.spo2_fiable = 1; mov.movimiento = 0.1f;
    COMPRUEBA(constantes_criticas(&mov, NULL), "the same saturation, still and reliable, does");

    printf("Alert: revoked monitor\n");
    aviso_t a; aviso_iniciar(&a, CLAVE_EQUIPO); uint8_t tr[AVISO_BYTES]; msg_aviso_valido_t v;
    aviso_revocar(&a, 17);
    aviso_construir(tr, CLAVE_EQUIPO, 17, 50, 48.6, 35.0, 200, MOTIVO_HEMORRAGIA);
    COMPRUEBA(aviso_verificar(&a, tr, &v) == -3, "a well-signed alert from a revoked monitor is rejected");

    printf("Tourniquet: only a medic can loosen it\n");
    bus_iniciar();
    static torniquete_t tq; torniquete_iniciar(&tq, 195); tq.clave_medico = CLAVE_MEDICO; torniquete_conectar(&tq);
    mensaje_t o = { .tipo = MSG_ORDEN_TORNIQUETE }; o.u.orden.inflar = 1; o.u.orden.objetivo_mmhg = 229;
    bus_publicar(&o); bus_repartir();
    o.u.orden.inflar = 0; bus_publicar(&o); bus_repartir();
    COMPRUEBA(tq.activo && tq.intentos_aflojar == 1, "an unsigned loosen order is ignored and the alarm goes off");
    msg_autoriza_t au = { .nonce = 7 };
    firma8(CLAVE_FALSA, "AFLOJAR", 7, 0, au.mac);
    COMPRUEBA(torniquete_autorizar(&tq, &au) != 0 && tq.activo, "nor with a signature that is not the medic's");
    firma8(CLAVE_MEDICO, "AFLOJAR", 7, 0, au.mac);
    COMPRUEBA(torniquete_autorizar(&tq, &au) == 0 && !tq.activo, "with the medic's signature, it loosens");
    tq.activo = 1;
    COMPRUEBA(torniquete_autorizar(&tq, &au) != 0 && tq.activo, "the same authorisation repeated is not valid");

    printf("Black box\n");
    registro_t r;
    registro_abrir(&r, "out/prueba_caja.log");
    registro_apuntar(&r, 1, "mision", "Valid alert");
    registro_apuntar(&r, 2, "mision", "Taking off");
    registro_apuntar(&r, 3, "cofre", "Kit on the ground");
    registro_cerrar(&r);
    unsigned n;
    COMPRUEBA(registro_verificar("out/prueba_caja.log", &n) == 0 && n == 3, "the hash chain checks out");
    FILE *f = fopen("out/prueba_caja.log", "r+");
    if (f) { fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, l / 2, SEEK_SET); fputc('X', f); fclose(f); }
    COMPRUEBA(registro_verificar("out/prueba_caja.log", &n) > 0, "if someone changes a line, it shows");
}

static void hex(const uint8_t *b, int n, char *s) { for (int i = 0; i < n; i++) sprintf(s + 2 * i, "%02x", b[i]); }

/* Tramas de referencia generadas con pymavlink 2 (common.xml). */
#define REF_HB  "fd09000000010100000007000000160c8104038a1a"
#define REF_CL  "fd2000000501bf4c00000000000000000000000000000000000000000000000000000000f04254000101de87"
#define REF_POS "fd1c0000c8010121000040e20100adf5031d076aef1400e20400c0d40100020df4ff05002823819c"
#define REF_OBJ "fd3500000701bf56000000000000adf5031d076aef140000f0420000000000000000000000000000000000000000000000000000000000000000f80f010106c62c"
#define REF_ACK "fd0200000901014d00009001976a"
#define REF_BAT "fd2400000b0101930000b0040000a08c0000ff7f70adffffffffffffffffffffffffffffffffffff860b0001033ff522"
#define REF_EXT "fd0200000c0101f50000040230e0"

static int igual_hex(const uint8_t *t, size_t n, const char *ref)
{
    static char s[2 * MAV_TRAMA_MAX + 1];
    hex(t, (int)n, s);
    return strcmp(s, ref) == 0;
}

/* pasa una trama en hexadecimal por el lector; 1 si sale un mensaje bueno */
static int leer_hex(const char *ref, mav_msg_t *m)
{
    mav_lector_t l;
    memset(&l, 0, sizeof l);
    int ok = 0;
    for (size_t i = 0; ref[i] && ref[i + 1]; i += 2) {
        unsigned v;
        sscanf(ref + i, "%2x", &v);
        ok |= mav_leer_byte(&l, (uint8_t)v, m);
    }
    return ok;
}

int main(void)
{
    mundo_reiniciar();
    char s[65]; uint8_t h[32];
    printf("Cryptography\n");
    sha256((const uint8_t *)"abc", 3, h); hex(h, 32, s);
    COMPRUEBA(strcmp(s, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0, "SHA-256 of \"abc\" (official vector)");
    sha256((const uint8_t *)"", 0, h); hex(h, 32, s);
    COMPRUEBA(strcmp(s, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0, "SHA-256 of empty input");
    hmac_sha256((const uint8_t *)"Jefe", 4, (const uint8_t *)"what do ya want for nothing?", 28, h); hex(h, 32, s);
    COMPRUEBA(strcmp(s, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843") == 0, "HMAC-SHA256 (RFC 4231, case 2)");

    printf("20-byte alert\n");
    uint8_t clave[32] = "clave-de-prueba-del-equipo-0001", otra[32] = "otra", t[AVISO_BYTES];
    aviso_t a; aviso_iniciar(&a, clave); msg_aviso_valido_t v;
    aviso_construir(t, clave, 17, 5, 48.6798765, 35.1234567, 200, MOTIVO_HEMORRAGIA);
    COMPRUEBA(aviso_verificar(&a, t, &v) == 0 && v.soldado == 17 && fabs(v.lat - 48.6798765) < 1e-6 && v.motivo == MOTIVO_HEMORRAGIA, "a good alert is accepted and read correctly");
    COMPRUEBA(aviso_verificar(&a, t, &v) == -2, "the same alert repeated is rejected");
    aviso_construir(t, otra, 17, 6, 48.6, 35.1, 200, 1);
    COMPRUEBA(aviso_verificar(&a, t, &v) == -1, "an alert signed with another key is rejected");
    aviso_construir(t, clave, 17, 7, 48.6, 35.1, 200, 1); t[14] ^= 1;
    COMPRUEBA(aviso_verificar(&a, t, &v) == -1, "an alert with a flipped bit is rejected");
    aviso_construir(t, clave, 17, 8, 48.6798765, 35.1234567, 200, MOTIVO_HEMORRAGIA);
    int32_t lat_claro = (int32_t)lround(48.6798765 * 1e7), lat_trama;
    memcpy(&lat_trama, t + 6, 4);
    COMPRUEBA(lat_trama != lat_claro, "the position is not in clear: whoever records the burst does not know where the casualty is");
    uint8_t t2[AVISO_BYTES];
    aviso_construir(t2, clave, 17, 9, 48.6798765, 35.1234567, 200, MOTIVO_HEMORRAGIA);
    COMPRUEBA(memcmp(t + 6, t2 + 6, 8) != 0, "the same place encrypts differently with another counter");

    printf("Monitor and triage\n");
    msg_constantes_t c = { .fc = 135, .pas = 85, .spo2 = 95, .fr = 25, .irc = 0.3f }; uint8_t mot; msg_kit_t k;
    COMPRUEBA(constantes_criticas(&c, &mot), "severe bleeding raises an alert");
    triaje_evaluar(&c, MOTIVO_HEMORRAGIA, &k);
    COMPRUEBA(k.n >= 4 && strcmp(k.comp[0], "M1") == 0 && k.urgencia == URG_INMEDIATA, "bleeding: tourniquets first and immediate urgency");
    msg_constantes_t e = { .fc = 145, .pas = 132, .spo2 = 97, .fr = 30, .irc = 0.82f };
    COMPRUEBA(!constantes_criticas(&e, &mot), "physical effort (high pulse, normal blood pressure) raises no alert");
    msg_constantes_t nt = { .fc = 125, .pas = 100, .spo2 = 85, .fr = 34, .irc = 0.6f };
    triaje_evaluar(&nt, MOTIVO_RESPIRATORIO, &k);
    int r6 = 0; for (int i = 0; i < k.n; i++) if (!strcmp(k.comp[i], "R6")) r6 = 1;
    COMPRUEBA(r6, "pneumothorax: chest seals in the kit (R6)");

    printf("Flight energy\n");
    COMPRUEBA(vuelo_energia_necesaria(&PERFIL_ALA_FURTIVA, 40000, 0) < PERFIL_ALA_FURTIVA.energia_util_wh, "a 40 km mission fits the battery");
    COMPRUEBA(vuelo_energia_necesaria(&PERFIL_ALA_FURTIVA, 70000, 0) > PERFIL_ALA_FURTIVA.energia_util_wh, "a 70 km mission does not fit and is rejected");

    printf("Tourniquet (50 Hz control loop)\n");
    bus_iniciar(); torniquete_t tq; torniquete_iniciar(&tq, 195);
    tq.activo = 1; tq.objetivo = 229;
    double ts = 0;
#define t ts
    for (; t < 120; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(tq.t_alcanza > 0 && tq.t_alcanza < 15, "reaches the pressure in under 15 s");
    COMPRUEBA(fabs(tq.p - 229) < 6, "stays within ±6 mmHg of the target");
    torniquete_fuga(&tq, 0.02); for (; t < 240; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(fabs(tq.p - 229) < 8, "with a leak ten times bigger it stays on target");
    double antes = tq.p; torniquete_caer_proceso(&tq, t, 0.4);
    for (double fin = t + 0.4; t < fin; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(antes - tq.p < 5, "if the process is down for 0.4 s, the pressure drops less than 5 mmHg (valve closed)");
    for (double fin = t + 30; t < fin; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(tq.t_sangrando == 0, "it never drops below the arterial occlusion pressure");

    printf("MAVLink v2 (compared with pymavlink)\n");
    uint8_t tr[MAV_TRAMA_MAX * 2];
    static char txt[MAV_TRAMA_MAX * 4 + 1];
    size_t n;
    mav_heartbeat_t hb = { 7, MAV_TYPE_VTOL_FIXEDROTOR, MAV_AUTOPILOT_PX4, MAV_MODE_FLAG_SAFETY_ARMED | 1, 4 };
    n = mav_heartbeat(tr, 0, 1, 1, &hb);
    COMPRUEBA(igual_hex(tr, n, REF_HB), "HEARTBEAT identical byte by byte");
    mav_command_long_t cl;
    memset(&cl, 0, sizeof cl);
    cl.command = MAV_CMD_NAV_VTOL_TAKEOFF; cl.p[6] = 120; cl.target_system = 1; cl.target_component = 1;
    n = mav_command_long(tr, 5, 1, MAV_COMP_QNX, &cl);
    COMPRUEBA(igual_hex(tr, n, REF_CL), "COMMAND_LONG (VTOL take-off to 120 m) identical byte by byte");
    mav_posicion_t po = { 123456, 486798765, 351234567, 320000, 120000, 3330, -12, 5, 9000 };
    n = mav_posicion(tr, 200, 1, 1, &po);
    COMPRUEBA(igual_hex(tr, n, REF_POS), "GLOBAL_POSITION_INT identical byte by byte");
    mav_objetivo_t ob = { 0, 486798765, 351234567, 120.0f, 0x0FF8, MAV_FRAME_GLOBAL_RELATIVE_ALT_INT };
    n = mav_objetivo(tr, 7, 1, MAV_COMP_QNX, &ob);
    COMPRUEBA(igual_hex(tr, n, REF_OBJ), "SET_POSITION_TARGET_GLOBAL_INT identical byte by byte");
    mav_command_ack_t ak = { MAV_CMD_COMPONENT_ARM_DISARM, MAV_RESULT_ACCEPTED };
    n = mav_command_ack(tr, 9, 1, 1, &ak);
    COMPRUEBA(igual_hex(tr, n, REF_ACK), "COMMAND_ACK identical byte by byte (with truncated payload)");
    mav_bateria_t ba = { 1200, 36000, 2950, 44400, 63 };
    n = mav_bateria(tr, 11, 1, 1, &ba);
    COMPRUEBA(igual_hex(tr, n, REF_BAT), "BATTERY_STATUS identical byte by byte");
    mav_estado_ext_t ex = { MAV_VTOL_STATE_FW, MAV_LANDED_STATE_IN_AIR };
    n = mav_estado_ext(tr, 12, 1, 1, &ex);
    COMPRUEBA(igual_hex(tr, n, REF_EXT), "EXTENDED_SYS_STATE identical byte by byte");

    mav_msg_t mm;
    mav_posicion_t po2;
    mav_bateria_t ba2;
    mav_command_long_t cl2;
    int ok = leer_hex(REF_POS, &mm) && mm.msgid == MAV_GLOBAL_POSITION_INT;
    if (ok) { mav_leer_posicion(&mm, &po2); ok = po2.lat == 486798765 && po2.vy == -12 && po2.hdg == 9000; }
    COMPRUEBA(ok, "reads a GLOBAL_POSITION_INT from pymavlink");
    ok = leer_hex(REF_BAT, &mm) && mm.msgid == MAV_BATTERY_STATUS;
    if (ok) { mav_leer_bateria(&mm, &ba2); ok = ba2.energy_consumed == 36000 && ba2.remaining == 63 && ba2.current_battery == 2950; }
    COMPRUEBA(ok, "reads a BATTERY_STATUS from pymavlink");
    ok = leer_hex(REF_CL, &mm) && mm.msgid == MAV_COMMAND_LONG;
    if (ok) { mav_leer_command_long(&mm, &cl2); ok = cl2.command == MAV_CMD_NAV_VTOL_TAKEOFF && cl2.p[6] == 120.0f; }
    COMPRUEBA(ok, "reads a COMMAND_LONG that arrives with a truncated payload");
    char roto[sizeof REF_POS];
    strcpy(roto, REF_POS);
    roto[40] = roto[40] == '0' ? '1' : '0';
    COMPRUEBA(!leer_hex(roto, &mm), "a frame with a flipped bit is dropped by the CRC");

    msg_orden_vuelo_t ov = { ORD_IR_A, 48.6798765, 35.1234567, 120, 0 }, ov2;
    uint8_t sq = 0;
    uint16_t cmd;
    n = mav_desde_orden(tr, &sq, &ov);
    hex(tr, (int)n, txt);
    ok = leer_hex(txt, &mm) && mav_a_orden(&mm, &ov2, &cmd);
    COMPRUEBA(ok && ov2.orden == ORD_IR_A && fabs(ov2.lat - 48.6798765) < 1e-7 && ov2.alt_m == 120,
              "a 'go to' order survives the trip through MAVLink");

    printf("Autopilot (what the Pixhawk does)\n");
    static piloto_t pl;
    piloto_iniciar(&pl, &PERFIL_ALA_FURTIVA, 48.5, 35.0, 0);
    msg_orden_vuelo_t o = { ORD_DESPEGAR, 0, 0, 120, 0 };
    piloto_orden(&pl, &o);
    for (int i = 0; i < 3000; i++) piloto_paso(&pl, 0.02);
    COMPRUEBA(pl.v.alt_m == 0 && pl.v.energia_wh == PERFIL_ALA_FURTIVA.energia_util_wh, "unarmed, it neither takes off nor uses energy");
    o.orden = ORD_ARMAR; piloto_orden(&pl, &o);
    o.orden = ORD_DESPEGAR; piloto_orden(&pl, &o);
    for (int i = 0; i < 3500; i++) piloto_paso(&pl, 0.02);
    COMPRUEBA(fabs(pl.v.alt_m - 120) < 0.5 && pl.en_posicion, "armed, it takes off to 120 m");
    o.orden = ORD_TRANSICION_ALA; piloto_orden(&pl, &o);
    for (int i = 0; i < 750; i++) piloto_paso(&pl, 0.02);
    o.orden = ORD_IR_A; o.lat = 48.5 + 10000 / 111195.0; o.lon = 35.0;
    piloto_orden(&pl, &o);
    for (int i = 0; i < 20000 && !pl.en_posicion; i++) piloto_paso(&pl, 0.02);
    COMPRUEBA(pl.en_posicion && fabs(pl.n - 10000) < 31, "reaches a point 10 km north");

    pruebas_nuevas();

    printf("\n%d passed, %d failed\n", pasadas, fallos);
    return fallos ? 1 : 0;
}
