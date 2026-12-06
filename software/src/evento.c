/* evento.c: publica eventos en el bus (ver evento.h). */
#include "evento.h"
#include "bus.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void evento(double t, const char *pieza, const char *fmt, ...)
{
    mensaje_t m = { .tipo = MSG_EVENTO };
    m.u.evento.t = (float)t;
    snprintf(m.u.evento.pieza, sizeof m.u.evento.pieza, "%s", pieza);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m.u.evento.texto, sizeof m.u.evento.texto, fmt, ap);
    va_end(ap);
    bus_publicar(&m);
}
