/* buscador: los últimos metros, en su propio proceso.
 *   - cámara térmica y baliza UWB (src/buscador.c): encontrar al herido correcto;
 *   - LiDAR (src/lidar.c): altura real y hueco limpio para el cable. Las
 *     medidas las lee de /dev/lidar, el driver del sensor. */
#include "bus.h"
#include "comun.h"
#include "piezas.h"
#include <fcntl.h>
#include <unistd.h>

static int fd_lidar = -1;

/* lee una muestra de /dev/lidar; con barrido, pide antes el del escáner */
static int leer_lidar(void *ctx, int barrido, lidar_muestra_t *m)
{
    (void)ctx;
    if (fd_lidar == -1) fd_lidar = open("/dev/lidar", O_RDWR);
    if (fd_lidar == -1) return -1;
    if (barrido && write(fd_lidar, "B", 1) != 1) return -1;
    if (read(fd_lidar, m, sizeof *m) != (ssize_t)sizeof *m) return -1;
    return 0;
}

int main(void)
{
    static buscador_t b;
    static lidar_t l;
    comun_iniciar("buscador");
    buscador_iniciar(&b, CLAVE_EQUIPO);
    lidar_iniciar(&l, leer_lidar, NULL);
    if (bus_abrir("buscador") != 0) return 1;
    buscador_conectar(&b);
    lidar_conectar(&l);
    registro("Ready: 8.5 Hz thermal camera and UWB beacon for the casualty; LiDAR on /dev/lidar for the cable gap");
    double t_prev = reloj_sim();
    while (!bus_salida_pedida()) {
        bus_esperar(0.05);
        double t = reloj_sim();
        buscador_paso(&b, t);
        if (t > t_prev) lidar_paso(&l, t, t - t_prev);
        t_prev = t;
    }
    if (l.emision_s > 0) registro("The 905 nm scanner emitted for %.0f s over the whole mission", l.emision_s);
    if (fd_lidar != -1) close(fd_lidar);
    bus_cerrar();
    return 0;
}
