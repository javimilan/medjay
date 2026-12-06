/* mavlink.c: tramas MAVLink v2 y los mensajes que usamos (ver mavlink.h).
 *
 * Trama v2: 0xFD, largo, incompat, compat, secuencia, sistema, componente,
 * id de mensaje (3 bytes), carga y CRC-16/MCRF4XX (2 bytes). El CRC cubre todo
 * menos el 0xFD y termina con el byte crc_extra propio de cada mensaje. Los
 * campos van en little-endian y ordenados de mayor a menor tamaño. */
#include "mavlink.h"
#include <math.h>
#include <string.h>

/* ---------- CRC ---------- */
uint16_t mav_crc(const uint8_t *b, size_t n, uint16_t crc)
{
    for (size_t i = 0; i < n; i++) {
        uint8_t t = (uint8_t)(b[i] ^ (crc & 0xFF));
        t ^= (uint8_t)(t << 4);
        crc = (uint16_t)((crc >> 8) ^ ((uint16_t)t << 8) ^ ((uint16_t)t << 3) ^ (t >> 4));
    }
    return crc;
}

static const struct { uint32_t id; uint8_t extra, largo; } TABLA[] = {
    { MAV_HEARTBEAT, 50, 9 },
    { MAV_GPS_RAW_INT, 24, 30 },
    { MAV_GLOBAL_POSITION_INT, 104, 28 },
    { MAV_COMMAND_LONG, 152, 33 },
    { MAV_COMMAND_ACK, 143, 3 },
    { MAV_SET_POSITION_TARGET_GLOBAL_INT, 5, 53 },
    { MAV_VISION_POSITION_ESTIMATE, 158, 32 },
    { MAV_BATTERY_STATUS, 154, 36 },
    { MAV_EXTENDED_SYS_STATE, 130, 2 },
};

int mav_crc_extra(uint32_t msgid, uint8_t *extra, uint8_t *largo)
{
    for (size_t i = 0; i < sizeof TABLA / sizeof TABLA[0]; i++)
        if (TABLA[i].id == msgid) { *extra = TABLA[i].extra; if (largo) *largo = TABLA[i].largo; return 0; }
    return -1;
}

size_t mav_empaquetar(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp,
                      uint32_t msgid, const uint8_t *carga, uint8_t largo)
{
    uint8_t extra = 0;
    mav_crc_extra(msgid, &extra, NULL);
    while (largo > 1 && carga[largo - 1] == 0) largo--;         /* MAVLink 2 quita los ceros del final */
    t[0] = 0xFD; t[1] = largo; t[2] = 0; t[3] = 0; t[4] = seq; t[5] = sys; t[6] = comp;
    t[7] = (uint8_t)msgid; t[8] = (uint8_t)(msgid >> 8); t[9] = (uint8_t)(msgid >> 16);
    memcpy(t + 10, carga, largo);
    uint16_t crc = mav_crc(t + 1, 9u + largo, 0xFFFF);
    crc = mav_crc(&extra, 1, crc);
    t[10 + largo] = (uint8_t)crc;
    t[11 + largo] = (uint8_t)(crc >> 8);
    return 12u + largo;
}

/* ---------- lectura ---------- */
int mav_leer_byte(mav_lector_t *l, uint8_t c, mav_msg_t *m)
{
    if (l->n == 0 && c != 0xFD) return 0;                        /* esperando el inicio */
    l->b[l->n++] = c;
    if (l->n < 10) return 0;
    size_t largo = l->b[1];
    size_t firma = (l->b[2] & 0x01) ? 13 : 0;
    size_t total = 12 + largo + firma;
    if (l->n < total) return 0;

    uint32_t id = l->b[7] | (uint32_t)l->b[8] << 8 | (uint32_t)l->b[9] << 16;
    uint8_t extra, maximo;
    int ok = 0, roto = 0;
    if (mav_crc_extra(id, &extra, &maximo) != 0) l->desconocidas++;   /* no lo usamos: se salta */
    else {
        uint16_t crc = mav_crc(l->b + 1, 9 + largo, 0xFFFF);
        crc = mav_crc(&extra, 1, crc);
        if ((crc & 0xFF) == l->b[10 + largo] && (crc >> 8) == l->b[11 + largo]) {
            memset(m->carga, 0, sizeof m->carga);
            memcpy(m->carga, l->b + 10, largo);
            m->msgid = id; m->seq = l->b[4]; m->sys = l->b[5]; m->comp = l->b[6];
            l->buenas++;
            ok = 1;
        } else { l->malas++; roto = 1; }
    }
    if (roto) {
        /* trama rota: vuelve a buscar un 0xFD a partir del segundo byte */
        size_t i = 1;
        while (i < l->n && l->b[i] != 0xFD) i++;
        memmove(l->b, l->b + i, l->n - i);
        l->n -= i;
        return 0;
    }
    l->n = 0;
    return ok;
}

/* ---------- empaquetado de campos ---------- */
static uint8_t *p8(uint8_t *b, uint8_t v) { *b = v; return b + 1; }
static uint8_t *p16(uint8_t *b, uint16_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); return b + 2; }
static uint8_t *p32(uint8_t *b, uint32_t v) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> (8 * i)); return b + 4; }
static uint8_t *p64(uint8_t *b, uint64_t v) { for (int i = 0; i < 8; i++) b[i] = (uint8_t)(v >> (8 * i)); return b + 8; }
static uint8_t *pf(uint8_t *b, float f) { uint32_t v; memcpy(&v, &f, 4); return p32(b, v); }
static const uint8_t *l8(const uint8_t *b, uint8_t *v) { *v = *b; return b + 1; }
static const uint8_t *l16(const uint8_t *b, uint16_t *v) { *v = (uint16_t)(b[0] | b[1] << 8); return b + 2; }
static const uint8_t *l32(const uint8_t *b, uint32_t *v) { *v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; return b + 4; }
static const uint8_t *l64(const uint8_t *b, uint64_t *v) { uint32_t a, c; l32(b, &a); l32(b + 4, &c); *v = a | (uint64_t)c << 32; return b + 8; }
static const uint8_t *lf(const uint8_t *b, float *f) { uint32_t v; b = l32(b, &v); memcpy(f, &v, 4); return b; }
static const uint8_t *li32(const uint8_t *b, int32_t *v) { uint32_t u; b = l32(b, &u); *v = (int32_t)u; return b; }
static const uint8_t *li16(const uint8_t *b, int16_t *v) { uint16_t u; b = l16(b, &u); *v = (int16_t)u; return b; }

size_t mav_heartbeat(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_heartbeat_t *h)
{
    uint8_t c[9], *b = c;
    b = p32(b, h->custom_mode); b = p8(b, h->type); b = p8(b, h->autopilot);
    b = p8(b, h->base_mode); b = p8(b, h->system_status); p8(b, 3);            /* mavlink_version */
    return mav_empaquetar(t, seq, sys, comp, MAV_HEARTBEAT, c, sizeof c);
}

size_t mav_command_long(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_command_long_t *x)
{
    uint8_t c[33], *b = c;
    for (int i = 0; i < 7; i++) b = pf(b, x->p[i]);
    b = p16(b, x->command); b = p8(b, x->target_system); b = p8(b, x->target_component); p8(b, x->confirmation);
    return mav_empaquetar(t, seq, sys, comp, MAV_COMMAND_LONG, c, sizeof c);
}

size_t mav_command_ack(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_command_ack_t *a)
{
    uint8_t c[3], *b = c;
    b = p16(b, a->command); p8(b, a->result);
    return mav_empaquetar(t, seq, sys, comp, MAV_COMMAND_ACK, c, sizeof c);
}

size_t mav_objetivo(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_objetivo_t *o)
{
    uint8_t c[53], *b = c;
    memset(c, 0, sizeof c);
    b = p32(b, o->time_boot_ms); b = p32(b, (uint32_t)o->lat); b = p32(b, (uint32_t)o->lon); b = pf(b, o->alt);
    b += 4 * 8;                                                  /* vx..yaw_rate a cero */
    b = p16(b, o->type_mask); b = p8(b, MAV_SYS_PIXHAWK); b = p8(b, MAV_COMP_PIXHAWK); p8(b, o->frame);
    return mav_empaquetar(t, seq, sys, comp, MAV_SET_POSITION_TARGET_GLOBAL_INT, c, sizeof c);
}

size_t mav_posicion(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_posicion_t *p)
{
    uint8_t c[28], *b = c;
    b = p32(b, p->time_boot_ms); b = p32(b, (uint32_t)p->lat); b = p32(b, (uint32_t)p->lon);
    b = p32(b, (uint32_t)p->alt); b = p32(b, (uint32_t)p->relative_alt);
    b = p16(b, (uint16_t)p->vx); b = p16(b, (uint16_t)p->vy); b = p16(b, (uint16_t)p->vz); p16(b, p->hdg);
    return mav_empaquetar(t, seq, sys, comp, MAV_GLOBAL_POSITION_INT, c, sizeof c);
}

size_t mav_gps(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_gps_t *g)
{
    uint8_t c[30], *b = c;
    b = p64(b, g->time_usec); b = p32(b, (uint32_t)g->lat); b = p32(b, (uint32_t)g->lon); b = p32(b, (uint32_t)g->alt);
    b = p16(b, g->eph); b = p16(b, g->epv); b = p16(b, g->vel); b = p16(b, g->cog);
    b = p8(b, g->fix_type); p8(b, g->satellites);
    return mav_empaquetar(t, seq, sys, comp, MAV_GPS_RAW_INT, c, sizeof c);
}

size_t mav_bateria(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_bateria_t *x)
{
    uint8_t c[36], *b = c;
    b = p32(b, (uint32_t)x->current_consumed); b = p32(b, (uint32_t)x->energy_consumed);
    b = p16(b, (uint16_t)INT16_MAX);                             /* temperatura: desconocida */
    b = p16(b, x->voltage0);
    for (int i = 1; i < 10; i++) b = p16(b, UINT16_MAX);         /* resto de celdas: no hay */
    b = p16(b, (uint16_t)x->current_battery);
    b = p8(b, 0); b = p8(b, 1); b = p8(b, 3);                    /* id, función: todo, tipo: LiPo */
    p8(b, (uint8_t)x->remaining);
    return mav_empaquetar(t, seq, sys, comp, MAV_BATTERY_STATUS, c, sizeof c);
}

size_t mav_estado_ext(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_estado_ext_t *e)
{
    uint8_t c[2] = { e->vtol_state, e->landed_state };
    return mav_empaquetar(t, seq, sys, comp, MAV_EXTENDED_SYS_STATE, c, sizeof c);
}

size_t mav_vision(uint8_t *t, uint8_t seq, uint8_t sys, uint8_t comp, const mav_vision_t *v)
{
    uint8_t c[32], *b = c;
    memset(c, 0, sizeof c);
    b = p64(b, v->usec); b = pf(b, v->x); b = pf(b, v->y); pf(b, v->z);  /* roll, pitch, yaw a cero */
    return mav_empaquetar(t, seq, sys, comp, MAV_VISION_POSITION_ESTIMATE, c, sizeof c);
}

void mav_leer_heartbeat(const mav_msg_t *m, mav_heartbeat_t *h)
{
    const uint8_t *b = m->carga;
    b = l32(b, &h->custom_mode); b = l8(b, &h->type); b = l8(b, &h->autopilot);
    b = l8(b, &h->base_mode); l8(b, &h->system_status);
}

void mav_leer_command_long(const mav_msg_t *m, mav_command_long_t *x)
{
    const uint8_t *b = m->carga;
    for (int i = 0; i < 7; i++) b = lf(b, &x->p[i]);
    b = l16(b, &x->command); b = l8(b, &x->target_system); b = l8(b, &x->target_component); l8(b, &x->confirmation);
}

void mav_leer_command_ack(const mav_msg_t *m, mav_command_ack_t *a)
{
    const uint8_t *b = m->carga;
    b = l16(b, &a->command); l8(b, &a->result);
}

void mav_leer_objetivo(const mav_msg_t *m, mav_objetivo_t *o)
{
    const uint8_t *b = m->carga;
    b = l32(b, &o->time_boot_ms); b = li32(b, &o->lat); b = li32(b, &o->lon); b = lf(b, &o->alt);
    b += 4 * 8;
    b = l16(b, &o->type_mask); b += 2; l8(b, &o->frame);
}

void mav_leer_posicion(const mav_msg_t *m, mav_posicion_t *p)
{
    const uint8_t *b = m->carga;
    b = l32(b, &p->time_boot_ms); b = li32(b, &p->lat); b = li32(b, &p->lon); b = li32(b, &p->alt); b = li32(b, &p->relative_alt);
    b = li16(b, &p->vx); b = li16(b, &p->vy); b = li16(b, &p->vz); l16(b, &p->hdg);
}

void mav_leer_gps(const mav_msg_t *m, mav_gps_t *g)
{
    const uint8_t *b = m->carga;
    b = l64(b, &g->time_usec); b = li32(b, &g->lat); b = li32(b, &g->lon); b = li32(b, &g->alt);
    b = l16(b, &g->eph); b = l16(b, &g->epv); b = l16(b, &g->vel); b = l16(b, &g->cog);
    b = l8(b, &g->fix_type); l8(b, &g->satellites);
}

void mav_leer_bateria(const mav_msg_t *m, mav_bateria_t *x)
{
    const uint8_t *b = m->carga;
    int16_t temp;
    b = li32(b, &x->current_consumed); b = li32(b, &x->energy_consumed); b = li16(b, &temp);
    b = l16(b, &x->voltage0); b += 2 * 9;
    b = li16(b, &x->current_battery); b += 3;
    x->remaining = (int8_t)*b;
}

void mav_leer_estado_ext(const mav_msg_t *m, mav_estado_ext_t *e) { e->vtol_state = m->carga[0]; e->landed_state = m->carga[1]; }

void mav_leer_vision(const mav_msg_t *m, mav_vision_t *v)
{
    const uint8_t *b = m->carga;
    b = l64(b, &v->usec); b = lf(b, &v->x); b = lf(b, &v->y); lf(b, &v->z);
}

/* ---------- órdenes de vuelo <-> MAVLink ----------
 *   ORD_ARMAR / DESARMAR   COMMAND_LONG MAV_CMD_COMPONENT_ARM_DISARM (p1 = 1 / 0)
 *   ORD_DESPEGAR           COMMAND_LONG MAV_CMD_NAV_VTOL_TAKEOFF (p7 = altura)
 *   ORD_TRANSICION_ALA     COMMAND_LONG MAV_CMD_DO_VTOL_TRANSITION (p1 = FW) + DO_CHANGE_ALTITUDE
 *   ORD_ESTACIONARIO       COMMAND_LONG MAV_CMD_DO_VTOL_TRANSITION (p1 = MC) + DO_CHANGE_ALTITUDE
 *   ORD_IR_A               SET_POSITION_TARGET_GLOBAL_INT (solo posición)
 *   ORD_ATERRIZAR          COMMAND_LONG MAV_CMD_NAV_VTOL_LAND
 *   ORD_FUENTE_NAV         COMMAND_LONG MAV_CMD_USER_1 (p1 = GPS 0, visual 1, a estima 2).
 *                          Con PX4 de verdad serían los parámetros EKF2_GPS_CTRL y
 *                          EKF2_EV_CTRL, y la posición visual por VISION_POSITION_ESTIMATE. */
static size_t comando(uint8_t *t, uint8_t *seq, uint16_t cmd, float p1, float p7)
{
    mav_command_long_t c;
    memset(&c, 0, sizeof c);
    c.command = cmd; c.p[0] = p1; c.p[6] = p7;
    c.target_system = MAV_SYS_PIXHAWK; c.target_component = MAV_COMP_PIXHAWK;
    return mav_command_long(t, (*seq)++, MAV_SYS_QNX, MAV_COMP_QNX, &c);
}

static size_t altura(uint8_t *t, uint8_t *seq, float alt)
{
    mav_command_long_t c;
    memset(&c, 0, sizeof c);
    c.command = MAV_CMD_DO_CHANGE_ALTITUDE; c.p[0] = alt; c.p[1] = MAV_FRAME_GLOBAL_RELATIVE_ALT_INT;
    c.target_system = MAV_SYS_PIXHAWK; c.target_component = MAV_COMP_PIXHAWK;
    return mav_command_long(t, (*seq)++, MAV_SYS_QNX, MAV_COMP_QNX, &c);
}

size_t mav_desde_orden(uint8_t *s, uint8_t *seq, const msg_orden_vuelo_t *o)
{
    size_t n = 0;
    switch (o->orden) {
    case ORD_ARMAR:          return comando(s, seq, MAV_CMD_COMPONENT_ARM_DISARM, 1, 0);
    case ORD_DESARMAR:       return comando(s, seq, MAV_CMD_COMPONENT_ARM_DISARM, 0, 0);
    case ORD_DESPEGAR:       return comando(s, seq, MAV_CMD_NAV_VTOL_TAKEOFF, 0, o->alt_m);
    case ORD_ATERRIZAR:      return comando(s, seq, MAV_CMD_NAV_VTOL_LAND, 0, 0);
    case ORD_FUENTE_NAV:     return comando(s, seq, MAV_CMD_USER_1, o->fuente, 0);
    case ORD_TRANSICION_ALA:
        n = comando(s, seq, MAV_CMD_DO_VTOL_TRANSITION, MAV_VTOL_STATE_FW, 0);
        return n + altura(s + n, seq, o->alt_m);
    case ORD_ESTACIONARIO:
        n = comando(s, seq, MAV_CMD_DO_VTOL_TRANSITION, MAV_VTOL_STATE_MC, 0);
        return n + altura(s + n, seq, o->alt_m);
    case ORD_IR_A: {
        mav_objetivo_t ob;
        memset(&ob, 0, sizeof ob);
        ob.lat = (int32_t)lround(o->lat * 1e7);
        ob.lon = (int32_t)lround(o->lon * 1e7);
        ob.alt = o->alt_m;
        ob.type_mask = 0x0FF8;                                   /* solo posición */
        ob.frame = MAV_FRAME_GLOBAL_RELATIVE_ALT_INT;
        return mav_objetivo(s, (*seq)++, MAV_SYS_QNX, MAV_COMP_QNX, &ob); }
    }
    return 0;
}

/* La Pixhawk recibe la orden. DO_CHANGE_ALTITUDE llega aparte y cambia la
 * altura de la última transición (se devuelve como orden con orden = 0). */
int mav_a_orden(const mav_msg_t *m, msg_orden_vuelo_t *o, uint16_t *cmd)
{
    memset(o, 0, sizeof *o);
    *cmd = 0;
    if (m->msgid == MAV_SET_POSITION_TARGET_GLOBAL_INT) {
        mav_objetivo_t ob;
        mav_leer_objetivo(m, &ob);
        o->orden = ORD_IR_A; o->lat = ob.lat / 1e7; o->lon = ob.lon / 1e7; o->alt_m = ob.alt;
        *cmd = MAV_SET_POSITION_TARGET_GLOBAL_INT;
        return 1;
    }
    if (m->msgid != MAV_COMMAND_LONG) return 0;
    mav_command_long_t c;
    mav_leer_command_long(m, &c);
    *cmd = c.command;
    switch (c.command) {
    case MAV_CMD_COMPONENT_ARM_DISARM: o->orden = c.p[0] > 0.5f ? ORD_ARMAR : ORD_DESARMAR; return 1;
    case MAV_CMD_NAV_VTOL_TAKEOFF:     o->orden = ORD_DESPEGAR; o->alt_m = c.p[6]; return 1;
    case MAV_CMD_NAV_VTOL_LAND:
    case MAV_CMD_NAV_LAND:             o->orden = ORD_ATERRIZAR; return 1;
    case MAV_CMD_DO_VTOL_TRANSITION:
        o->orden = (int)c.p[0] == MAV_VTOL_STATE_FW ? ORD_TRANSICION_ALA : ORD_ESTACIONARIO; return 1;
    case MAV_CMD_DO_CHANGE_ALTITUDE:   o->orden = 0; o->alt_m = c.p[0]; return 1;
    case MAV_CMD_USER_1:               o->orden = ORD_FUENTE_NAV; o->fuente = (uint8_t)c.p[0]; return 1;
    }
    return 0;
}
