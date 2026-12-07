/* lidar: el sensor LiDAR del dron (altímetro de 1535 nm y escáner de 905 nm),
 * simulado como un resource manager en /dev/lidar. En el dron sería el
 * driver del sensor; aquí las medidas salen del mundo simulado (src/lidar.c).
 *
 *   read()            una muestra (lidar_muestra_t): altura sobre lo que hay debajo
 *   write("B") + read()  la siguiente muestra trae además un barrido del escáner
 *
 * Si el caso tiene el LiDAR averiado, read() falla con EIO. */
#include "comun.h"
#include "lidar.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>

static resmgr_connect_funcs_t funcs_conexion;
static resmgr_io_funcs_t funcs_es;
static iofunc_attr_t atributos;
static int barrido_pedido;
static unsigned lecturas, barridos;
static volatile sig_atomic_t salir;

static void al_senal(int s) { (void)s; salir = 1; }

static int es_leer(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (st != EOK) return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    static lidar_muestra_t m;
    if (lidar_medir(NULL, barrido_pedido, &m) != 0) { barrido_pedido = 0; return EIO; }
    if (barrido_pedido) barridos++;
    barrido_pedido = 0;
    lecturas++;
    size_t n = msg->i.nbytes < sizeof m ? msg->i.nbytes : sizeof m;
    MsgReply(ctp->rcvid, (long)n, &m, n);
    return _RESMGR_NOREPLY;
}

static int es_escribir(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (st != EOK) return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    char c = 0;
    if (msg->i.nbytes >= 1 && resmgr_msgget(ctp, &c, 1, sizeof msg->i) == 1 && c == 'B') barrido_pedido = 1;
    _IO_SET_WRITE_NBYTES(ctp, msg->i.nbytes);
    return _RESMGR_NPARTS(0);
}

int main(void)
{
    comun_iniciar("lidar");
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = al_senal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    dispatch_t *dpp = dispatch_create();
    if (!dpp) { perror("lidar: dispatch_create"); return 1; }
    resmgr_attr_t ra;
    memset(&ra, 0, sizeof ra);
    ra.nparts_max = 1;
    ra.msg_max_size = 4096;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &funcs_conexion, _RESMGR_IO_NFUNCS, &funcs_es);
    funcs_es.read = es_leer;
    funcs_es.write = es_escribir;
    iofunc_attr_init(&atributos, S_IFCHR | 0666, NULL, NULL);
    if (resmgr_attach(dpp, &ra, "/dev/lidar", _FTYPE_ANY, 0, &funcs_conexion, &funcs_es, &atributos) == -1) {
        perror("lidar: resmgr_attach");
        return 1;
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    registro("Listo en /dev/lidar: altímetro de 1535 nm y escáner de 905 nm (simulados)");
    while (!salir) {
        dispatch_context_t *c = dispatch_block(ctp);
        if (!c) { if (errno == EINTR) continue; perror("lidar: dispatch_block"); break; }
        ctp = c;
        dispatch_handler(ctp);
    }
    registro("Fin: %u lecturas, %u barridos del escáner", lecturas, barridos);
    return 0;
}
