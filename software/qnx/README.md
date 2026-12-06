# MedJay en QNX: cada pieza en su proceso

> **Estado (03-12-2026):** compila con `qcc` (SDP 8.0) sin errores ni avisos y **funciona en QNX 8.0 dentro de QEMU**. La imagen de arranque es nuestra y se hace con `mkifs`. Probado de principio a fin: la misión completa con MAVLink, matar la IA en pleno vuelo (HAM la levanta), las incidencias del torniquete, el GPS falso, matar el vuelo y la radio, la radio inhibida y la estación de tierra. Las piezas son las mismas que pasan las 58 pruebas en el PC.
>
> **Ojo con las cifras de tiempo real:** en el sobremesa la virtualización está desactivada en la BIOS, así que QEMU emula la CPU (TCG). El retraso del lazo que sale (8 ms de media y 17 ms de máximo) es el de la emulación, no el de QNX. Para medirlo de verdad hay que activar la virtualización (KVM o WHPX) o usar una Raspberry Pi 4.

## Los procesos

17 programas. Cada uno está aislado y se habla con los demás por paso de mensajes (`MsgSend`/`MsgReceive`).

| Programa | Qué hace | QNX |
|---|---|---|
| `medjay` | El supervisor, «el jefe»: lanza todo para un caso, pone bajo HAM a los críticos y da el resumen | HAM (`ham_attach`, reinicio al morir), `posix_spawn`, tabla de pids en memoria compartida |
| `pixhawk` | Hace de controladora de vuelo con PX4. En `/dev/pixhawk` habla MAVLink v2, como el puerto serie de una Pixhawk | *Resource manager* (`resmgr_attach`, `io_read`/`io_write`) |
| `vuelo` | Pasa las órdenes de la misión a MAVLink y la telemetría al bus. Publica el GPS y la cámara para la navegación | Hilo `SCHED_SPORADIC`: prioridad 45, 5 ms cada 20 ms. Vigilado por HAM |
| `navegacion` | Compara el GPS con la cámara. Detecta la suplantación, pasa a visual o a estima y se lo dice a la Pixhawk | Vigilado por HAM |
| `radio` | Enlace con el mando: inhibición, cola de órdenes que suben del suelo e IFF | Vigilado por HAM |
| `ia` | Propone el kit y pregunta por el altavoz dónde está la herida | Vigilado por HAM. Es la que se mata en el vídeo |
| `buscador` | Térmica a 8,5 Hz solo en los últimos metros y baliza UWB con reto de un solo uso | |
| `cofre` | Cabrestante sin aterrizar, enganche del cable y temperatura del plasma | |
| `torniquete` | Lazo de control a 50 Hz del manguito | Hilo `SCHED_SPORADIC`: prioridad 50, 5 ms cada 20 ms. Estado en memoria compartida para no soltar al reiniciarse. Vigilado por HAM |
| `manguito` | Hace de hardware del torniquete. Si el control calla 100 ms, para la bomba y cierra la válvula | `name_attach`, `TimerTimeout` |
| `aviso` | Comprueba la firma del aviso cifrado, las repeticiones y los monitores revocados | |
| `mision` | Máquina de estados de la misión | |
| `registro` | Caja negra con SHA-256 encadenado en `/dev/shmem/medjay_caja_negra.log`. `registro -v` la comprueba | |
| `estacion` | Puente con la estación de tierra por `/dev/ser2` (JSON) | Línea serie (`devc-ser8250`) |
| `monitor` | El monitor del soldado (simulado) y su baliza UWB | |
| `escena` | Los de fuera (mando, médico, compañero, enemigo, defensa aérea) y el mundo del caso | `kill` de verdad para las demos |
| `carga` | Satura la CPU para comparar con y sin tiempo real | Hilos `SCHED_FIFO` |

### Cómo se hablan

- **Registro y publicación:** cada pieza se registra como `medjay_<pieza>` (en `/dev/name/local/`). Publicar es mandar el mensaje con `MsgSend()` a cada pieza de su ruta (`src/rutas.c`).
- **Sin bloqueos:** cada proceso tiene un hilo receptor que solo hace `MsgReceive()`, guarda el mensaje y contesta al momento. Como nunca envía, dos procesos que se mandan cosas el uno al otro no se bloquean.
- **Reinicios:** si el destino se ha reiniciado, la conexión vieja falla. Se reabre con `name_open()` y se reintenta.
- **Mundo simulado:** lo que no es software del dron (dónde está de verdad, el herido, el GPS falso, la inhibición) vive en `/dev/shmem/medjay_mundo`. Lo leen solo los sensores simulados.
- **Tiempos:** la misión va acelerada (×10 por defecto, ×20 en las pruebas); el torniquete va siempre en tiempo real.

## Compilar y arrancar

Hace falta el SDP 8.0 con el paquete **«QNX SDP 8.0 High Availability Manager»** (se instala aparte en el Software Center). En Windows, desde Git Bash:

```
source ~/qnx800/qnxsdp-env.sh
cd software
make QNX=1 imagen            # los 17 programas y la imagen bin/qnx/x86_64/medjay.ifs
python qnx/imagen/qemu.py    # la arranca en QEMU con la consola en el terminal
```

- **La imagen** (`qnx/imagen/medjay.build`) lleva QNX, la consola serie, `ksh`, utilidades, HAM y los programas, todo en un archivo, sin disco. QEMU la arranca con `-kernel`. No hace falta `mkqnximage`, que en Windows no funciona bien.
- **`qemu.py`:**
  - **Comandos:** con `-c "comando"` (se puede repetir) los teclea y sale; `-o archivo` guarda la consola.
  - **Consolas:** la principal sale por 127.0.0.1:5555 y `/dev/ser2` por 127.0.0.1:5556, que es la que usa la estación.
- **QEMU en Windows:** el de MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-qemu`).
- **Otras compilaciones:**
  - **ARM de 64 bits** (Raspberry Pi 4): `make QNX=1 ARCH=aarch64le procesos`.
  - **Sin HAM:** `make QNX=1 HAM=0 procesos`. El supervisor reinicia él mismo a los que caigan.

Dentro de QNX:

```
medjay -h                    # los 24 casos
medjay -x 20 matar-ia        # misión ×20 y se mata la IA en pleno vuelo
medjay -x 20 -m veto         # manual: el veto lo das tú desde la estación de tierra
registro -v                  # comprueba la caja negra
```

## Las demos del vídeo

1. **Matar la IA en pleno vuelo** (`medjay -x 20 matar-ia`):
   - la escena le manda `SIGKILL` a mitad del crucero;
   - HAM la levanta («Reiniciada por HAM») y el vuelo ni se entera;
   - al llegar, la IA vuelve a preguntar dónde está la herida y la misión entrega;
   - el resumen dice «Reinicios de ia: 1 (HAM)».
2. **El torniquete no suelta** (`medjay -x 20 hemorragia20`), tras poner el manguito:
   - pinchazo a los 15 s, resbalón a los 30 s y `SIGKILL` al control a los 45 s;
   - el manguito: «el control lleva 100 ms sin hablar: paro la bomba y cierro la válvula»;
   - HAM levanta otro torniquete, que lee la memoria compartida y sigue apretando.
3. **Guerra electrónica:**
   - `suplantacion`: GPS falso; la navegación lo detecta y pasa a la cámara;
   - `inhibicion`: radio inhibida; el dron sigue y actúa sin el médico;
   - `noche-sin-gps`: no sabe dónde está y vuelve.
4. **Por qué tiempo real:** `carga -s 20` en otra consola mientras el torniquete aprieta, con `medjay` y con `medjay -n`. **Solo tiene sentido con la virtualización activada o en hardware.**

## Pendiente

- Activar la virtualización en la BIOS (o usar una Raspberry Pi) y medir de verdad el retraso del lazo, con y sin `carga`.
- Políticas de seguridad (`secpol`) para que cada proceso solo hable con quien debe: sería la «jaula» de verdad de la presentación y puntúa en el bonus de QNX.
- Cambiar la Pixhawk simulada por PX4 SITL cuando haya Linux. `vuelo` no cambia: ya habla MAVLink.
- Diseño de la estación de tierra con Arnau.
