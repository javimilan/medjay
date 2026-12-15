/* casos.c: los escenarios (ver casos.h). */
#include "casos.h"
#include <string.h>

#define H ESC_HEMORRAGIA

/* .nombre es el que se enseña (en inglés); .alias, el nombre antiguo en español, que se sigue aceptando */
const caso_t CASOS[] = {
    { .nombre = "bleed20", .alias = "hemorragia20", .descripcion = "Thigh bleed at 20 km, with tourniquet incidents", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .incidencias_tq = 1 },
    { .nombre = "bleed40", .alias = "hemorragia40", .descripcion = "Thigh bleed at 40 km", .escenario = H, .km = 40, .viento = 0, .zona = ZONA_PIERNA },
    { .nombre = "bleed50", .alias = "hemorragia50", .descripcion = "Thigh bleed at 50 km", .escenario = H, .km = 50, .viento = 0, .zona = ZONA_PIERNA },
    { .nombre = "bleed55", .alias = "hemorragia55", .descripcion = "Bleed at 55 km (beyond the battery range)", .escenario = H, .km = 55, .viento = 0, .zona = ZONA_PIERNA },
    { .nombre = "wind", .alias = "viento", .descripcion = "Bleed at 40 km with a 10 m/s wind", .escenario = H, .km = 40, .viento = 10, .zona = ZONA_PIERNA },
    { .nombre = "pneumothorax", .alias = "neumotorax", .descripcion = "Pneumothorax at 15 km", .escenario = ESC_NEUMOTORAX, .km = 15, .viento = 0, .zona = ZONA_TRONCO },
    { .nombre = "shock", .descripcion = "Shock from a groin wound at 30 km", .escenario = ESC_SHOCK, .km = 30, .viento = 0, .zona = ZONA_UNION },
    { .nombre = "torso", .descripcion = "Torso bleed at 20 km: a tourniquet is no use", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_TRONCO },
    { .nombre = "false-alarm", .alias = "falsa-alarma", .descripcion = "False alarm from physical effort", .escenario = ESC_FALSA_ALARMA, .km = 10, .viento = 0, .zona = ZONA_NO_SABE },
    { .nombre = "cancelled", .alias = "cancelado", .descripcion = "The soldier cancels the alert during the vibration", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .cancela = 1 },
    { .nombre = "forged", .alias = "falsificado", .descripcion = "Alert forged with a key that is not ours", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .clave_falsa = 1 },
    { .nombre = "replay", .alias = "repetido", .descripcion = "The enemy replays a recorded alert", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .repetir = 1 },
    { .nombre = "veto", .descripcion = "The command post vetoes the take-off", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .vetar = 1 },
    { .nombre = "decoy", .alias = "cebo", .descripcion = "Captured monitor: command revokes it with the drone in the air", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .cebo = 1 },
    { .nombre = "spoofing", .alias = "suplantacion", .descripcion = "Fake GPS mid-cruise (spoofing)", .escenario = H, .km = 25, .viento = 0, .zona = ZONA_PIERNA, .gps = 2 },
    { .nombre = "night-no-gps", .alias = "noche-sin-gps", .descripcion = "At night with the GPS jammed: no GPS and no camera", .escenario = H, .km = 25, .viento = 0, .zona = ZONA_PIERNA, .gps = 1, .de_noche = 1 },
    { .nombre = "jamming", .alias = "inhibicion", .descripcion = "Radio jammed from shortly after the alert", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .radio_desde = 40, .radio_hasta = 2400 },
    { .nombre = "humanitarian", .alias = "humanitario", .descripcion = "The beacon does not answer: casualty not verified", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .sin_baliza = 1 },
    { .nombre = "two-people", .alias = "dos-personas", .descripcion = "Another person nearby: the beacon says which one", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .otra_persona = 1 },
    { .nombre = "snag", .alias = "enganche", .descripcion = "The winch cable snags on the way down", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .enganche = 1 },
    { .nombre = "no-medic", .alias = "sin-medico", .descripcion = "Nobody confirms the kit: the drone acts alone", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .sin_medico = 1 },
    { .nombre = "tree", .alias = "arbol", .descripcion = "Casualty under a tree canopy: the LiDAR looks for a gap", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .arbol = 1 },
    { .nombre = "tree-no-lidar", .alias = "arbol-sin-lidar", .descripcion = "The same tree with the LiDAR broken", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .arbol = 1, .sin_lidar = 1 },
    { .nombre = "ditch", .alias = "zanja", .descripcion = "Casualty in a 1.5 m ditch: the LiDAR measures the real height", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .zanja_m = 1.5f },
    { .nombre = "kill-ai", .alias = "matar-ia", .descripcion = "The AI is killed mid-flight: the supervisor restarts it", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .matar = "ia" },
    { .nombre = "kill-radio", .alias = "matar-radio", .descripcion = "The radio is killed mid-flight: the supervisor restarts it", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .matar = "radio" },
    { .nombre = "kill-flight", .alias = "matar-vuelo", .descripcion = "The flight process is killed: the Pixhawk carries on and HAM restarts it", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .matar = "vuelo" },
};
const int N_CASOS = (int)(sizeof CASOS / sizeof CASOS[0]);

/* acepta el nombre inglés y el alias español */
const caso_t *caso_por_nombre(const char *nombre)
{
    for (int i = 0; i < N_CASOS; i++)
        if (!strcmp(CASOS[i].nombre, nombre) || (CASOS[i].alias && !strcmp(CASOS[i].alias, nombre))) return &CASOS[i];
    return NULL;
}
