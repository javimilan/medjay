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
#define COMPRUEBA(cond, txt) do { if (cond) { pasadas++; printf("  bien  %s\n", txt); } else { fallos++; printf("  MAL   %s\n", txt); } } while (0)

/* para escuchar lo que publica una pieza */
static mensaje_t ultimo[MSG__TOTAL];
static int cuenta[MSG__TOTAL];
static void oir(const mensaje_t *m, void *ctx) { (void)ctx; ultimo[m->tipo] = *m; cuenta[m->tipo]++; }
static void oir_todo(void) { memset(cuenta, 0, sizeof cuenta); for (int t = 1; t < MSG__TOTAL; t++) bus_suscribir((tipo_msg_t)t, oir, NULL); }

static int tiene(const msg_kit_t *k, const char *c) { for (int i = 0; i < k->n; i++) if (!strcmp(k->comp[i], c)) return 1; return 0; }

static void pruebas_nuevas(void)
{
    printf("Navegación con guerra electrónica\n");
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
              "GPS y cámara a 100 m durante 3 s: GPS suplantado, pasa a visual y se lo dice a la Pixhawk");
    mensaje_t tl = { .tipo = MSG_TELEMETRIA }; tl.u.telemetria.alt_m = 120; tl.u.telemetria.t = 9; bus_publicar(&tl);
    s.u.sensores.gps_fix = 0; s.u.sensores.vis_ok = 0; s.u.sensores.t = 10; bus_publicar(&s); bus_repartir();
    COMPRUEBA(nv.fuente == NAV_INERCIAL, "sin GPS ni cámara: navega a estima");

    printf("Radio: inhibición y cola\n");
    COMPRUEBA(fabs(lora_tiempo_aire_ms(7, 125, 1, 20, 8, 1, 0) - 56.6) < 0.5, "el aviso de 20 bytes está 57 ms en el aire (SF7, 125 kHz)");
    bus_iniciar(); oir_todo(); mundo_reiniciar();
    static enlace_t en; enlace_iniciar(&en); enlace_conectar(&en);
    mundo->radio_inhibida = 1; enlace_paso(&en, 1);
    mensaje_t sb = { .tipo = MSG_SUBIDA }; sb.u.subida.tipo = MSG_KIT_CONFIRMADO;
    bus_publicar(&sb); bus_repartir();
    COMPRUEBA(en.ncola == 1 && cuenta[MSG_KIT_CONFIRMADO] == 0, "sin enlace, la confirmación del médico espera en cola");
    mundo->radio_inhibida = 0; enlace_paso(&en, 30); bus_repartir();
    COMPRUEBA(cuenta[MSG_KIT_CONFIRMADO] == 1 && en.ncola == 0, "al volver el enlace se entrega");

    printf("Búsqueda final: baliza UWB\n");
    uint8_t mac[8];
    firma8(CLAVE_EQUIPO, "UWB", 1234, 17, mac);
    COMPRUEBA(firma8_ok(CLAVE_EQUIPO, "UWB", 1234, 17, mac), "la respuesta de la baliza con el reto actual vale");
    COMPRUEBA(!firma8_ok(CLAVE_EQUIPO, "UWB", 1235, 17, mac), "la misma respuesta no vale para otro reto (un solo uso)");
    COMPRUEBA(!firma8_ok(CLAVE_FALSA, "UWB", 1234, 17, mac), "una baliza con otra clave no vale");

    printf("Cofre y cabrestante\n");
    bus_iniciar(); oir_todo(); mundo_reiniciar();
    mundo->dron_alt = 20; mundo->herido_lat = mundo->dron_lat = 48.6; mundo->herido_lon = mundo->dron_lon = 35.0;
    static cofre_t cf; cofre_iniciar(&cf); cofre_conectar(&cf); cf.alt = 20;
    mensaje_t oc = { .tipo = MSG_ORDEN_COFRE }; oc.u.orden_cofre.accion = COFRE_BAJAR; bus_publicar(&oc); bus_repartir();
    double tc = 0;
    for (; tc < 200 && !cf.entregado; tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.entregado && tc > 39 && tc < 44, "baja 20 m a 0,5 m/s y suelta el cofre al notar el suelo");
    for (; tc < 300 && cf.estado != CF_RECOGIDO; tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.estado == CF_RECOGIDO && cf.cable == 0, "recoge el cable");
    mundo->enganche = 1; cofre_iniciar(&cf); cf.alt = 20; cf.bajar = 1;
    for (tc = 0; tc < 300 && !cf.entregado; tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.enganches == 2 && cf.entregado, "si el cable se engancha, sube y lo vuelve a intentar");

    printf("LiDAR\n");
    mundo_reiniciar();
    mundo->dron_alt = 20; mundo->herido_lat = mundo->dron_lat = 48.6; mundo->herido_lon = mundo->dron_lon = 35.0;
    lidar_muestra_t lm;
    mundo->suelo_herido = -1.5f;
    COMPRUEBA(lidar_medir(NULL, 0, &lm) == 0 && lm.agl_ok && fabsf(lm.agl_m - 21.5f) < 0.01f, "en una zanja de 1,5 m mide 21,5 m, no 20");
    mundo->suelo_herido = 0;
    mundo->nobst = 1; mundo->obst[0].lat = 48.6 - 1 / 111195.0; mundo->obst[0].lon = 35.0; mundo->obst[0].radio = 5; mundo->obst[0].altura = 12;
    COMPRUEBA(lidar_medir(NULL, 0, &lm) == 0 && fabsf(lm.agl_m - 8) < 0.01f, "bajo un árbol de 12 m, el altímetro ve las ramas a 8 m");
    bus_iniciar(); oir_todo();
    static lidar_t ld; lidar_iniciar(&ld, lidar_medir, NULL); lidar_conectar(&ld);
    mensaje_t tlm = { .tipo = MSG_TELEMETRIA }; tlm.u.telemetria.lat = 48.6; tlm.u.telemetria.lon = 35.0; tlm.u.telemetria.alt_m = 20;
    mensaje_t est = { .tipo = MSG_ESTADO_MISION }; est.u.estado.fase = F_LLEGADA;
    mensaje_t hp = { .tipo = MSG_HUECO_PEDIR }; hp.u.hueco.lat = 48.6; hp.u.hueco.lon = 35.0;
    bus_publicar(&tlm); bus_publicar(&est); bus_publicar(&hp); bus_repartir();
    lidar_paso(&ld, 1, 0.02); bus_repartir();
    COMPRUEBA(ld.hueco == HUECO_AL_LADO && ld.aparte > 5 && ld.aparte <= 8 && cuenta[MSG_LIDAR],
              "con ramas encima del herido busca un hueco limpio a menos de 8 m");
    COMPRUEBA(ld.emision_s > 0 && ld.emision_s < 5, "el escáner de 905 nm solo emite unos segundos");
    mundo->nobst = 0; bus_publicar(&hp); bus_repartir(); lidar_paso(&ld, 2, 0.02);
    COMPRUEBA(ld.hueco == HUECO_ENCIMA, "sin nada encima, baja el cofre donde está");
    mundo->lidar_roto = 1;
    COMPRUEBA(lidar_medir(NULL, 1, &lm) == -1, "un LiDAR averiado no da medidas inventadas");
    mundo->lidar_roto = 0;
    mundo->nobst = 1; cofre_iniciar(&cf); cf.alt = 20; cf.bajar = 1; mundo->enganche = 0;
    for (tc = 0; tc < 400 && !(cf.fallo && cf.estado == CF_RECOGIDO); tc += 0.02) cofre_paso(&cf, tc, 0.02);
    COMPRUEBA(cf.fallo && !cf.entregado && cf.enganches == 3, "bajo las ramas, al tercer enganche recoge el cofre y no insiste");

    printf("Triaje según dónde está la herida\n");
    msg_constantes_t c = { .fc = 135, .pas = 85, .spo2 = 95, .fr = 25, .irc = 0.3f, .spo2_fiable = 1 };
    msg_kit_t k;
    triaje_evaluar_zona(&c, MOTIVO_HEMORRAGIA, ZONA_PIERNA, &k);
    COMPRUEBA(tiene(&k, "M1") && tiene(&k, "M2"), "en la pierna: torniquetes");
    triaje_evaluar_zona(&c, MOTIVO_HEMORRAGIA, ZONA_UNION, &k);
    COMPRUEBA(!tiene(&k, "M1") && tiene(&k, "M3") && tiene(&k, "C7"), "en la ingle: gasas hemostáticas y plasma, sin torniquete");
    triaje_evaluar_zona(&c, MOTIVO_HEMORRAGIA, ZONA_TRONCO, &k);
    COMPRUEBA(!tiene(&k, "M1") && !tiene(&k, "M3") && tiene(&k, "C7"), "en el tronco: plasma, nada que comprimir");

    printf("Monitor: combinar señales\n");
    msg_constantes_t mov = { .fc = 140, .pas = 130, .spo2 = 86, .fr = 28, .irc = 0.85f, .movimiento = 0.9f, .spo2_fiable = 0 };
    COMPRUEBA(!constantes_criticas(&mov, NULL), "saturación baja corriendo (no fiable) no da aviso por sí sola");
    mov.spo2_fiable = 1; mov.movimiento = 0.1f;
    COMPRUEBA(constantes_criticas(&mov, NULL), "la misma saturación, quieto y fiable, sí");

    printf("Aviso: monitor revocado\n");
    aviso_t a; aviso_iniciar(&a, CLAVE_EQUIPO); uint8_t tr[AVISO_BYTES]; msg_aviso_valido_t v;
    aviso_revocar(&a, 17);
    aviso_construir(tr, CLAVE_EQUIPO, 17, 50, 48.6, 35.0, 200, MOTIVO_HEMORRAGIA);
    COMPRUEBA(aviso_verificar(&a, tr, &v) == -3, "un aviso bien firmado de un monitor revocado se rechaza");

    printf("Torniquete: solo lo afloja un sanitario\n");
    bus_iniciar();
    static torniquete_t tq; torniquete_iniciar(&tq, 195); tq.clave_medico = CLAVE_MEDICO; torniquete_conectar(&tq);
    mensaje_t o = { .tipo = MSG_ORDEN_TORNIQUETE }; o.u.orden.inflar = 1; o.u.orden.objetivo_mmhg = 229;
    bus_publicar(&o); bus_repartir();
    o.u.orden.inflar = 0; bus_publicar(&o); bus_repartir();
    COMPRUEBA(tq.activo && tq.intentos_aflojar == 1, "una orden de aflojar sin firma se ignora y salta la alarma");
    msg_autoriza_t au = { .nonce = 7 };
    firma8(CLAVE_FALSA, "AFLOJAR", 7, 0, au.mac);
    COMPRUEBA(torniquete_autorizar(&tq, &au) != 0 && tq.activo, "con una firma que no es del médico, tampoco");
    firma8(CLAVE_MEDICO, "AFLOJAR", 7, 0, au.mac);
    COMPRUEBA(torniquete_autorizar(&tq, &au) == 0 && !tq.activo, "con la firma del médico, lo afloja");
    tq.activo = 1;
    COMPRUEBA(torniquete_autorizar(&tq, &au) != 0 && tq.activo, "la misma autorización repetida no vale");

    printf("Caja negra\n");
    registro_t r;
    registro_abrir(&r, "out/prueba_caja.log");
    registro_apuntar(&r, 1, "mision", "Aviso válido");
    registro_apuntar(&r, 2, "mision", "Despega");
    registro_apuntar(&r, 3, "cofre", "Cofre en el suelo");
    registro_cerrar(&r);
    unsigned n;
    COMPRUEBA(registro_verificar("out/prueba_caja.log", &n) == 0 && n == 3, "la cadena de hashes cuadra");
    FILE *f = fopen("out/prueba_caja.log", "r+");
    if (f) { fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, l / 2, SEEK_SET); fputc('X', f); fclose(f); }
    COMPRUEBA(registro_verificar("out/prueba_caja.log", &n) > 0, "si alguien cambia una línea, se nota");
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
    printf("Criptografía\n");
    sha256((const uint8_t *)"abc", 3, h); hex(h, 32, s);
    COMPRUEBA(strcmp(s, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0, "SHA-256 de \"abc\" (vector oficial)");
    sha256((const uint8_t *)"", 0, h); hex(h, 32, s);
    COMPRUEBA(strcmp(s, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0, "SHA-256 vacío");
    hmac_sha256((const uint8_t *)"Jefe", 4, (const uint8_t *)"what do ya want for nothing?", 28, h); hex(h, 32, s);
    COMPRUEBA(strcmp(s, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843") == 0, "HMAC-SHA256 (RFC 4231, caso 2)");

    printf("Aviso de 20 bytes\n");
    uint8_t clave[32] = "clave-de-prueba-del-equipo-0001", otra[32] = "otra", t[AVISO_BYTES];
    aviso_t a; aviso_iniciar(&a, clave); msg_aviso_valido_t v;
    aviso_construir(t, clave, 17, 5, 48.6798765, 35.1234567, 200, MOTIVO_HEMORRAGIA);
    COMPRUEBA(aviso_verificar(&a, t, &v) == 0 && v.soldado == 17 && fabs(v.lat - 48.6798765) < 1e-6 && v.motivo == MOTIVO_HEMORRAGIA, "un aviso bueno se acepta y se lee bien");
    COMPRUEBA(aviso_verificar(&a, t, &v) == -2, "el mismo aviso repetido se rechaza");
    aviso_construir(t, otra, 17, 6, 48.6, 35.1, 200, 1);
    COMPRUEBA(aviso_verificar(&a, t, &v) == -1, "un aviso firmado con otra clave se rechaza");
    aviso_construir(t, clave, 17, 7, 48.6, 35.1, 200, 1); t[14] ^= 1;
    COMPRUEBA(aviso_verificar(&a, t, &v) == -1, "un aviso con un bit cambiado se rechaza");
    aviso_construir(t, clave, 17, 8, 48.6798765, 35.1234567, 200, MOTIVO_HEMORRAGIA);
    int32_t lat_claro = (int32_t)lround(48.6798765 * 1e7), lat_trama;
    memcpy(&lat_trama, t + 6, 4);
    COMPRUEBA(lat_trama != lat_claro, "la posición no va en claro: quien grabe la ráfaga no sabe dónde está el herido");
    uint8_t t2[AVISO_BYTES];
    aviso_construir(t2, clave, 17, 9, 48.6798765, 35.1234567, 200, MOTIVO_HEMORRAGIA);
    COMPRUEBA(memcmp(t + 6, t2 + 6, 8) != 0, "el mismo sitio cifra distinto con otro contador");

    printf("Monitor y triaje\n");
    msg_constantes_t c = { .fc = 135, .pas = 85, .spo2 = 95, .fr = 25, .irc = 0.3f }; uint8_t mot; msg_kit_t k;
    COMPRUEBA(constantes_criticas(&c, &mot), "hemorragia grave da aviso");
    triaje_evaluar(&c, MOTIVO_HEMORRAGIA, &k);
    COMPRUEBA(k.n >= 4 && strcmp(k.comp[0], "M1") == 0 && k.urgencia == URG_INMEDIATA, "hemorragia: torniquetes primero y urgencia inmediata");
    msg_constantes_t e = { .fc = 145, .pas = 132, .spo2 = 97, .fr = 30, .irc = 0.82f };
    COMPRUEBA(!constantes_criticas(&e, &mot), "esfuerzo físico (pulso alto, tensión normal) no da aviso");
    msg_constantes_t nt = { .fc = 125, .pas = 100, .spo2 = 85, .fr = 34, .irc = 0.6f };
    triaje_evaluar(&nt, MOTIVO_RESPIRATORIO, &k);
    int r6 = 0; for (int i = 0; i < k.n; i++) if (!strcmp(k.comp[i], "R6")) r6 = 1;
    COMPRUEBA(r6, "neumotórax: propone parches de tórax (R6)");

    printf("Energía de vuelo\n");
    COMPRUEBA(vuelo_energia_necesaria(&PERFIL_ALA_FURTIVA, 40000, 0) < PERFIL_ALA_FURTIVA.energia_util_wh, "una misión a 40 km cabe en la batería");
    COMPRUEBA(vuelo_energia_necesaria(&PERFIL_ALA_FURTIVA, 70000, 0) > PERFIL_ALA_FURTIVA.energia_util_wh, "una misión a 70 km no cabe y se rechaza");

    printf("Torniquete (lazo de control a 50 Hz)\n");
    bus_iniciar(); torniquete_t tq; torniquete_iniciar(&tq, 195);
    tq.activo = 1; tq.objetivo = 229;
    double ts = 0;
#define t ts
    for (; t < 120; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(tq.t_alcanza > 0 && tq.t_alcanza < 15, "llega a la presión en menos de 15 s");
    COMPRUEBA(fabs(tq.p - 229) < 6, "se queda a ±6 mmHg del objetivo");
    torniquete_fuga(&tq, 0.02); for (; t < 240; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(fabs(tq.p - 229) < 8, "con una fuga diez veces mayor sigue en el objetivo");
    double antes = tq.p; torniquete_caer_proceso(&tq, t, 0.4);
    for (double fin = t + 0.4; t < fin; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(antes - tq.p < 5, "si cae el proceso 0,4 s, la presión baja menos de 5 mmHg (válvula cerrada)");
    for (double fin = t + 30; t < fin; t += 0.02) torniquete_paso(&tq, t, 0.02);
    COMPRUEBA(tq.t_sangrando == 0, "en ningún momento baja de la presión de oclusión arterial");

    printf("MAVLink v2 (comparado con pymavlink)\n");
    uint8_t tr[MAV_TRAMA_MAX * 2];
    static char txt[MAV_TRAMA_MAX * 4 + 1];
    size_t n;
    mav_heartbeat_t hb = { 7, MAV_TYPE_VTOL_FIXEDROTOR, MAV_AUTOPILOT_PX4, MAV_MODE_FLAG_SAFETY_ARMED | 1, 4 };
    n = mav_heartbeat(tr, 0, 1, 1, &hb);
    COMPRUEBA(igual_hex(tr, n, REF_HB), "HEARTBEAT igual byte a byte");
    mav_command_long_t cl;
    memset(&cl, 0, sizeof cl);
    cl.command = MAV_CMD_NAV_VTOL_TAKEOFF; cl.p[6] = 120; cl.target_system = 1; cl.target_component = 1;
    n = mav_command_long(tr, 5, 1, MAV_COMP_QNX, &cl);
    COMPRUEBA(igual_hex(tr, n, REF_CL), "COMMAND_LONG (despegue VTOL a 120 m) igual byte a byte");
    mav_posicion_t po = { 123456, 486798765, 351234567, 320000, 120000, 3330, -12, 5, 9000 };
    n = mav_posicion(tr, 200, 1, 1, &po);
    COMPRUEBA(igual_hex(tr, n, REF_POS), "GLOBAL_POSITION_INT igual byte a byte");
    mav_objetivo_t ob = { 0, 486798765, 351234567, 120.0f, 0x0FF8, MAV_FRAME_GLOBAL_RELATIVE_ALT_INT };
    n = mav_objetivo(tr, 7, 1, MAV_COMP_QNX, &ob);
    COMPRUEBA(igual_hex(tr, n, REF_OBJ), "SET_POSITION_TARGET_GLOBAL_INT igual byte a byte");
    mav_command_ack_t ak = { MAV_CMD_COMPONENT_ARM_DISARM, MAV_RESULT_ACCEPTED };
    n = mav_command_ack(tr, 9, 1, 1, &ak);
    COMPRUEBA(igual_hex(tr, n, REF_ACK), "COMMAND_ACK igual byte a byte (con la carga recortada)");
    mav_bateria_t ba = { 1200, 36000, 2950, 44400, 63 };
    n = mav_bateria(tr, 11, 1, 1, &ba);
    COMPRUEBA(igual_hex(tr, n, REF_BAT), "BATTERY_STATUS igual byte a byte");
    mav_estado_ext_t ex = { MAV_VTOL_STATE_FW, MAV_LANDED_STATE_IN_AIR };
    n = mav_estado_ext(tr, 12, 1, 1, &ex);
    COMPRUEBA(igual_hex(tr, n, REF_EXT), "EXTENDED_SYS_STATE igual byte a byte");

    mav_msg_t mm;
    mav_posicion_t po2;
    mav_bateria_t ba2;
    mav_command_long_t cl2;
    int ok = leer_hex(REF_POS, &mm) && mm.msgid == MAV_GLOBAL_POSITION_INT;
    if (ok) { mav_leer_posicion(&mm, &po2); ok = po2.lat == 486798765 && po2.vy == -12 && po2.hdg == 9000; }
    COMPRUEBA(ok, "lee una GLOBAL_POSITION_INT de pymavlink");
    ok = leer_hex(REF_BAT, &mm) && mm.msgid == MAV_BATTERY_STATUS;
    if (ok) { mav_leer_bateria(&mm, &ba2); ok = ba2.energy_consumed == 36000 && ba2.remaining == 63 && ba2.current_battery == 2950; }
    COMPRUEBA(ok, "lee un BATTERY_STATUS de pymavlink");
    ok = leer_hex(REF_CL, &mm) && mm.msgid == MAV_COMMAND_LONG;
    if (ok) { mav_leer_command_long(&mm, &cl2); ok = cl2.command == MAV_CMD_NAV_VTOL_TAKEOFF && cl2.p[6] == 120.0f; }
    COMPRUEBA(ok, "lee un COMMAND_LONG que llega con la carga recortada");
    char roto[sizeof REF_POS];
    strcpy(roto, REF_POS);
    roto[40] = roto[40] == '0' ? '1' : '0';
    COMPRUEBA(!leer_hex(roto, &mm), "una trama con un bit cambiado se descarta por el CRC");

    msg_orden_vuelo_t ov = { ORD_IR_A, 48.6798765, 35.1234567, 120, 0 }, ov2;
    uint8_t sq = 0;
    uint16_t cmd;
    n = mav_desde_orden(tr, &sq, &ov);
    hex(tr, (int)n, txt);
    ok = leer_hex(txt, &mm) && mav_a_orden(&mm, &ov2, &cmd);
    COMPRUEBA(ok && ov2.orden == ORD_IR_A && fabs(ov2.lat - 48.6798765) < 1e-7 && ov2.alt_m == 120,
              "una orden «ir a» sobrevive al viaje por MAVLink");

    printf("Piloto (lo que hace la Pixhawk)\n");
    static piloto_t pl;
    piloto_iniciar(&pl, &PERFIL_ALA_FURTIVA, 48.5, 35.0, 0);
    msg_orden_vuelo_t o = { ORD_DESPEGAR, 0, 0, 120, 0 };
    piloto_orden(&pl, &o);
    for (int i = 0; i < 3000; i++) piloto_paso(&pl, 0.02);
    COMPRUEBA(pl.v.alt_m == 0 && pl.v.energia_wh == PERFIL_ALA_FURTIVA.energia_util_wh, "sin armar no despega ni gasta");
    o.orden = ORD_ARMAR; piloto_orden(&pl, &o);
    o.orden = ORD_DESPEGAR; piloto_orden(&pl, &o);
    for (int i = 0; i < 3500; i++) piloto_paso(&pl, 0.02);
    COMPRUEBA(fabs(pl.v.alt_m - 120) < 0.5 && pl.en_posicion, "armado, despega hasta 120 m");
    o.orden = ORD_TRANSICION_ALA; piloto_orden(&pl, &o);
    for (int i = 0; i < 750; i++) piloto_paso(&pl, 0.02);
    o.orden = ORD_IR_A; o.lat = 48.5 + 10000 / 111195.0; o.lon = 35.0;
    piloto_orden(&pl, &o);
    for (int i = 0; i < 20000 && !pl.en_posicion; i++) piloto_paso(&pl, 0.02);
    COMPRUEBA(pl.en_posicion && fabs(pl.n - 10000) < 31, "llega a un punto a 10 km al norte");

    pruebas_nuevas();

    printf("\n%d bien, %d mal\n", pasadas, fallos);
    return fallos ? 1 : 0;
}
