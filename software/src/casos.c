/* casos.c: los escenarios (ver casos.h). */
#include "casos.h"
#include <string.h>

#define H ESC_HEMORRAGIA

const caso_t CASOS[] = {
    { .nombre = "hemorragia20", .descripcion = "Hemorragia de muslo a 20 km, con incidencias en el torniquete", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .incidencias_tq = 1 },
    { .nombre = "hemorragia40", .descripcion = "Hemorragia de muslo a 40 km", .escenario = H, .km = 40, .viento = 0, .zona = ZONA_PIERNA },
    { .nombre = "hemorragia50", .descripcion = "Hemorragia de muslo a 50 km", .escenario = H, .km = 50, .viento = 0, .zona = ZONA_PIERNA },
    { .nombre = "hemorragia55", .descripcion = "Hemorragia a 55 km (no cabe en la batería)", .escenario = H, .km = 55, .viento = 0, .zona = ZONA_PIERNA },
    { .nombre = "viento", .descripcion = "Hemorragia a 40 km con 10 m/s de viento", .escenario = H, .km = 40, .viento = 10, .zona = ZONA_PIERNA },
    { .nombre = "neumotorax", .descripcion = "Neumotórax a 15 km", .escenario = ESC_NEUMOTORAX, .km = 15, .viento = 0, .zona = ZONA_TRONCO },
    { .nombre = "shock", .descripcion = "Shock por herida en la ingle a 30 km", .escenario = ESC_SHOCK, .km = 30, .viento = 0, .zona = ZONA_UNION },
    { .nombre = "torso", .descripcion = "Hemorragia en el tronco a 20 km: no sirve el torniquete", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_TRONCO },
    { .nombre = "falsa-alarma", .descripcion = "Falsa alarma por esfuerzo físico", .escenario = ESC_FALSA_ALARMA, .km = 10, .viento = 0, .zona = ZONA_NO_SABE },
    { .nombre = "cancelado", .descripcion = "El soldado cancela el aviso durante la vibración", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .cancela = 1 },
    { .nombre = "falsificado", .descripcion = "Aviso falsificado con una clave que no es nuestra", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .clave_falsa = 1 },
    { .nombre = "repetido", .descripcion = "El enemigo repite un aviso grabado", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .repetir = 1 },
    { .nombre = "veto", .descripcion = "El puesto de mando veta el despegue", .escenario = H, .km = 10, .viento = 0, .zona = ZONA_PIERNA, .vetar = 1 },
    { .nombre = "cebo", .descripcion = "Monitor capturado: el mando lo revoca con el dron en el aire", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .cebo = 1 },
    { .nombre = "suplantacion", .descripcion = "GPS falso en pleno crucero (suplantación)", .escenario = H, .km = 25, .viento = 0, .zona = ZONA_PIERNA, .gps = 2 },
    { .nombre = "noche-sin-gps", .descripcion = "De noche y con el GPS inhibido: sin GPS ni cámara", .escenario = H, .km = 25, .viento = 0, .zona = ZONA_PIERNA, .gps = 1, .de_noche = 1 },
    { .nombre = "inhibicion", .descripcion = "Radio inhibida desde poco después del aviso", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .radio_desde = 40, .radio_hasta = 2400 },
    { .nombre = "humanitario", .descripcion = "La baliza no contesta: herido sin verificar", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .sin_baliza = 1 },
    { .nombre = "dos-personas", .descripcion = "Hay otra persona al lado: la baliza dice cuál es", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .otra_persona = 1 },
    { .nombre = "enganche", .descripcion = "El cable del cabrestante se engancha al bajar", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .enganche = 1 },
    { .nombre = "sin-medico", .descripcion = "Nadie confirma el kit: el dron actúa solo", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .sin_medico = 1 },
    { .nombre = "arbol", .descripcion = "Herido bajo la copa de un árbol: el LiDAR busca un hueco", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .arbol = 1 },
    { .nombre = "arbol-sin-lidar", .descripcion = "El mismo árbol con el LiDAR averiado", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .arbol = 1, .sin_lidar = 1 },
    { .nombre = "zanja", .descripcion = "Herido en una zanja de 1,5 m: el LiDAR mide la altura de verdad", .escenario = H, .km = 15, .viento = 0, .zona = ZONA_PIERNA, .zanja_m = 1.5f },
    { .nombre = "matar-ia", .descripcion = "Se mata la IA en pleno vuelo: el supervisor la levanta", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .matar = "ia" },
    { .nombre = "matar-radio", .descripcion = "Se mata la radio en pleno vuelo: el supervisor la levanta", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .matar = "radio" },
    { .nombre = "matar-vuelo", .descripcion = "Se mata el proceso de vuelo: la Pixhawk sigue y HAM lo levanta", .escenario = H, .km = 20, .viento = 0, .zona = ZONA_PIERNA, .matar = "vuelo" },
};
const int N_CASOS = (int)(sizeof CASOS / sizeof CASOS[0]);

const caso_t *caso_por_nombre(const char *nombre)
{
    for (int i = 0; i < N_CASOS; i++) if (!strcmp(CASOS[i].nombre, nombre)) return &CASOS[i];
    return NULL;
}
