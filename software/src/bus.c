/* bus.c: cola de mensajes en memoria para simular en el PC. */
#include "bus.h"
#include <string.h>

#define COLA_MAX 512
#define SUSC_MAX 64

static mensaje_t cola[COLA_MAX];
static int cabeza, cuenta;
static struct { tipo_msg_t tipo; manejador_t f; void *ctx; } susc[SUSC_MAX];
static int nsusc;

void bus_iniciar(void) { cabeza = cuenta = nsusc = 0; }

int bus_suscribir(tipo_msg_t tipo, manejador_t f, void *ctx)
{
    if (nsusc >= SUSC_MAX) return -1;
    susc[nsusc].tipo = tipo; susc[nsusc].f = f; susc[nsusc].ctx = ctx; nsusc++;
    return 0;
}

int bus_publicar(const mensaje_t *m)
{
    if (cuenta >= COLA_MAX) return -1;
    cola[(cabeza + cuenta) % COLA_MAX] = *m;
    cuenta++;
    return 0;
}

int bus_repartir(void)
{
    int entregados = 0;
    /* los manejadores pueden publicar más mensajes: se reparten en la misma pasada */
    while (cuenta > 0) {
        mensaje_t m = cola[cabeza];
        cabeza = (cabeza + 1) % COLA_MAX; cuenta--;
        for (int i = 0; i < nsusc; i++)
            if (susc[i].tipo == m.tipo) { susc[i].f(&m, susc[i].ctx); entregados++; }
    }
    return entregados;
}
