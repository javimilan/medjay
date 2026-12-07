/* lidar.h: lo que da el LiDAR del dron.
 *
 * Dos sensores, los dos apuntando hacia abajo:
 *   - altímetro láser de 1535 nm (clase de 14 a 33 g): distancia a lo que
 *     hay justo debajo, sea suelo o ramas. Esa longitud de onda queda fuera de
 *     lo que ven las gafas de visión nocturna de 3.ª generación (cortan hacia
 *     900-940 nm), así que puede ir encendido toda la bajada.
 *   - escáner tipo LightWare SF45/B (58 g, 0,2-50 m, hasta 320°), inclinado
 *     hacia abajo: un barrido da la altura de lo que hay alrededor del punto
 *     de entrega. Es de 905 nm, en el borde de lo que ven esas gafas: solo se
 *     enciende unos segundos en estacionario, y el tiempo queda registrado.
 *
 * En el PC las medidas salen del mundo simulado (lidar_medir). En QNX las da
 * el proceso lidar, un resource manager en /dev/lidar: se leen con read(). */
#ifndef LIDAR_H
#define LIDAR_H

#include <stdint.h>

#define LIDAR_PUNTOS   208          /* 13 radios (0..12 m) × 16 direcciones */
#define LIDAR_ALCANCE  12.0f

typedef struct {
    float agl_m;                    /* altímetro: distancia a lo que hay debajo */
    uint8_t agl_ok;
    uint8_t barrido;                /* 1 si esta muestra trae el barrido del escáner */
    uint16_t n;
    struct { float dn, de, altura; } p[LIDAR_PUNTOS];   /* respecto al dron; altura de lo que hay sobre el suelo */
} lidar_muestra_t;

/* De dónde salen las medidas. barrido = 1 pide también el escáner.
 * Devuelve 0 si hay medida y -1 si el sensor no contesta. */
typedef int (*lidar_leer_t)(void *ctx, int barrido, lidar_muestra_t *m);

/* El sensor simulado: mide sobre el mundo (mundo.h). */
int lidar_medir(void *ctx, int barrido, lidar_muestra_t *m);

#endif
