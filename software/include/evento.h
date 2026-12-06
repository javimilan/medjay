/* evento.h: lo que pasa, para la caja negra y la estación de tierra. */
#ifndef EVENTO_H
#define EVENTO_H

/* Publica un MSG_EVENTO. t es el reloj de la misión. */
void evento(double t, const char *pieza, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

#endif
