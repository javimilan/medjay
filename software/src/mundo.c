/* mundo.c: el mundo simulado (ver mundo.h). */
#include "mundo.h"
#include <string.h>

static mundo_t local;
mundo_t *mundo = &local;

void mundo_reiniciar(void)
{
    memset(mundo, 0, sizeof *mundo);
    mundo->visual_ok = 1;
    mundo->baliza_ok = 1;
    mundo->temp_ambiente = 3.0f;          /* diciembre en el este de Ucrania */
    mundo->nobst = 0;
}
