# MedJay en QNX: cada pieza en su proceso

> **Estado (07-12-2026):** compila con `qcc` (SDP 8.0) sin errores ni avisos y **funciona en QNX 8.0 dentro de QEMU**. La imagen de arranque es nuestra y se hace con `mkifs`. Probado de principio a fin: la misión completa con MAVLink, matar la IA en pleno vuelo (HAM la levanta), las incidencias del torniquete, el GPS falso, matar el vuelo y la radio, la radio inhibida, el LiDAR bajo un árbol, la estación de tierra y **la política de seguridad obligatoria** (`secpol`, ver abajo). Las piezas son las mismas que pasan las 65 pruebas en el PC.
>
> **Tiempo real, medido con WHPX (07-12-2026):** con las dos CPU saturadas 20 s por `carga`, el torniquete con `SCHED_SPORADIC` no pierde ningún ciclo de 8260 y despierta como mucho 7,3 ms tarde (1 ms de media, que es el tic del reloj de QNX). Sin tiempo real (`medjay -n`) se congela 19,98 s. Ver «Medir el tiempo real» abajo. Sin aceleración (TCG) las cifras son las de la emulación (8 ms de media, 17 ms de máximo) y no valen.

## Los procesos

18 programas, más `intruso` para probar la política. Cada uno está aislado y se habla con los demás por paso de mensajes (`MsgSend`/`MsgReceive`).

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
| `lidar` | Hace de LiDAR: altímetro de 1535 nm y escáner de 905 nm. `read()` da una muestra; `write("B")` pide un barrido | *Resource manager* en `/dev/lidar` |
| `manguito` | Hace de hardware del torniquete. Si el control calla 100 ms, para la bomba y cierra la válvula | `name_attach`, `TimerTimeout` |
| `aviso` | Comprueba la firma del aviso cifrado, las repeticiones y los monitores revocados | |
| `mision` | Máquina de estados de la misión | |
| `registro` | Caja negra con SHA-256 encadenado en `/dev/shmem/medjay_caja_negra.log`. `registro -v` la comprueba | |
| `estacion` | Puente con la estación de tierra por `/dev/ser2` (JSON) | Línea serie (`devc-ser8250`) |
| `monitor` | El monitor del soldado (simulado) y su baliza UWB | |
| `escena` | Los de fuera (mando, médico, compañero, enemigo, defensa aérea) y el mundo del caso | `kill` de verdad para las demos |
| `carga` | Satura la CPU para comparar con y sin tiempo real | Hilos `SCHED_FIFO` |
| `intruso` | Hace de IA comprometida: pasa al tipo `ia_t` y prueba a abrir conexiones. No va en la misión | `secpol_transition_type`, `name_open`, `open` |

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
make QNX=1 imagen            # los 18 programas y la imagen bin/qnx/x86_64/medjay.ifs
make QNX=1 imagen-segura     # la misma imagen con la política obligatoria (medjay-segura.ifs)
python qnx/imagen/qemu.py    # la arranca en QEMU con la consola en el terminal
```

- **La imagen** (`qnx/imagen/medjay.build`) lleva QNX, la consola serie, `ksh`, utilidades, HAM y los programas, todo en un archivo, sin disco. QEMU la arranca con `-kernel`. No hace falta `mkqnximage`, que en Windows no funciona bien.
- **`qemu.py`:**
  - **Comandos:** con `-c "comando"` (se puede repetir) los teclea y sale; `-o archivo` guarda la consola.
  - **Consolas:** la principal sale por 127.0.0.1:5555 y `/dev/ser2` por 127.0.0.1:5556, que es la que usa la estación.
  - **Otra imagen:** `-i bin/qnx/x86_64/medjay-segura.ifs`.
  - **Aceleración:** `--acel whpx` en Windows o `--acel kvm` en Linux. Sin ella, QEMU emula la CPU.
- **QEMU en Windows:** el de MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-qemu`).
- **Otras compilaciones:**
  - **ARM de 64 bits** (Raspberry Pi 4): `make QNX=1 ARCH=aarch64le procesos`.
  - **Sin HAM:** `make QNX=1 HAM=0 procesos`. El supervisor reinicia él mismo a los que caigan.

Dentro de QNX:

```
medjay -h                    # los 27 casos
medjay -x 20 matar-ia        # misión ×20 y se mata la IA en pleno vuelo
medjay -x 20 -m veto         # manual: el veto lo das tú desde la estación de tierra
medjay -x 20 -p hemorragia20 # pruebas: matar procesos y saturar la CPU desde la estación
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
5. **Las mismas demos desde la estación de tierra** (`medjay -x 20 -p hemorragia20`, y `medjay -n -x 20 -p hemorragia20` para comparar): con `-p`, la página tiene un botón «Matar» en cada proceso que vigila HAM y otro para saturar la CPU 20 s con `carga`. Los ejecuta el proceso `estacion` dentro de QNX (un `SIGKILL` de verdad y `posix_spawn`); no son órdenes del mando ni pasan por la radio, y sin `-p` se ignoran. La gráfica de tiempo real enseña el peor retraso del lazo cada medio segundo y, después del apagón que provoca la carga, cuántos ciclos hizo y perdió mientras tanto. Ver [../../estacion/README.md](../../estacion/README.md).

## Medir el tiempo real

```
make QNX=1 imagen-whpx      # en Windows; en Linux basta la imagen normal
qnx/imagen/medir.sh whpx    # o: qnx/imagen/medir.sh kvm
```

Lanza `hemorragia40` (torniquete sin incidencias), espera a que el manguito apriete y satura las dos CPU 20 s con `carga` (hilos `SCHED_FIFO` a prioridad 20). Luego repite con `medjay -n`.

| Lazo del torniquete, con 20 s de carga | Ciclos | Perdidos | Retraso al despertar |
|---|---|---|---|
| `SCHED_SPORADIC`, prioridad 50 | 8260 | 0 | 1 ms de media, 7,3 ms de máximo |
| Prioridad normal (`medjay -n`) | 7260 | 1 | se congela 19,98 s, toda la carga |

Medido en QEMU con WHPX en el sobremesa (Ryzen 5 5600X, Windows 11). El log está en `docs/qemu/2026-12-07-tiempo-real-whpx.txt`. Un hipervisor sobre Windows no es un sistema de tiempo real: en el dron habrá que repetirlo en el hardware.

**Por qué hace falta `imagen-whpx`:** dentro de WHPX el arranque de QNX se para en «No system clock», porque no consigue medir sus relojes. La imagen le pasa las frecuencias a `startup-x86` (`-f 3700M,3700M,1193182H`; 3700M es la frecuencia base de la CPU, se cambia con `FREQ=`). Con eso, un `sleep 60` de QNX dura 59,99 s en el reloj de Windows. `qemu.py --acel whpx` usa `-cpu max`; con la CPU por defecto no arranca.

## Política de seguridad (`secpol`)

Cada proceso corre con su propio tipo y **solo puede abrir conexión con los procesos a los que manda mensajes** según `src/rutas.c`. Si alguien toma la IA, no llega al vuelo, a la Pixhawk ni al torniquete: QNX le cierra la puerta.

- **Cómo coge cada proceso su tipo:** al arrancar llama a `secpol_transition_type(NULL, "<su nombre>", 0)` (`qnx/comun.c`). Las reglas `derive_type` dicen a qué tipo pasa: `torniquete` da `torniquete_t` tanto si lo lanzó `medjay` como si lo reinició HAM. Sin política, la llamada no hace nada.
- **De dónde sale la política:**
  1. `make QNX=1 imagen-generar` hace una imagen con `secpolgenerate`, que no prohíbe nada y apunta todo lo que hace cada tipo;
  2. en ella volamos seis casos (con reinicios de HAM) y sacamos `cat /dev/secpolgenerate/policy` (guardada en `docs/qemu/2026-12-07-politica-aprendida.txt`);
  3. la revisamos a mano en [`imagen/medjay.secpol`](imagen/medjay.secpol): un tipo por pieza, cada regla con su porqué y lo que faltaba marcado como «añadido».
- **La imagen segura:** `make QNX=1 imagen-segura` compila la política en el PC (`secpolcompile`, sin `-m`: no se puede cambiar una vez cargada) y la mete en la imagen. Lo primero que hace el guion de arranque es `secpolpush`; luego arranca los servicios con `on -T <tipo>`. Las dos imágenes con política salen de `medjay.build` cambiando solo el guion de arranque (`imagen/arranque-generar.build` y `imagen/arranque-segura.build`).
- **La prueba** (en la imagen segura):

```
medjay -x 20 matar-ia > /dev/shmem/m.log 2>&1 &
pidin -f an_                 # cada proceso con su tipo: torniquete_t, vuelo_t, ia_t...
intruso
```

```
intruso: ahora soy ia_t, el tipo de la IA
  medjay_mision      la usa     abierta                  bien
  medjay_registro    la usa     abierta                  bien
  medjay_vuelo       no la usa  Operation not permitted  bien
  /dev/pixhawk       no la usa  Operation not permitted  bien
  medjay_torniquete  no la usa  Operation not permitted  bien
  medjay_manguito    no la usa  Operation not permitted  bien
  medjay_radio       no la usa  Operation not permitted  bien
intruso: la IA solo llega a lo que necesita
```

Con la política obligatoria, `matar-ia` y `hemorragia20` terminan igual que sin ella: entrega, reinicio de HAM y torniquete sin soltar. El log completo está en `docs/qemu/2026-12-07-secpol-segura.txt`. En la imagen normal, sin política, `intruso` abre todas las conexiones.

## Pendiente

- Repetir la medida del tiempo real en hardware (Raspberry Pi 4 con QNX 8.0).
- Cambiar la Pixhawk simulada por PX4 SITL cuando haya Linux. `vuelo` no cambia: ya habla MAVLink.
