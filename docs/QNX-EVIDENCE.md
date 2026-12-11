# QNX evidence

This page maps every QNX 8.0 feature MedJay uses to the exact lines that use it, and says how it was tested. All line numbers were checked with `grep -n` against this repository on 07-12-2026. To check them yourself:

```sh
cd software
grep -nE "MsgSend|MsgReceive|MsgReply|MsgError|name_attach|name_open" src/bus_qnx.c qnx/*.c
grep -nE "resmgr_attach|iofunc_|dispatch_" qnx/pixhawk.c qnx/lidar.c
grep -nE "SCHED_SPORADIC|sched_ss_|SCHED_FIFO" qnx/*.c
grep -nE "ham_" qnx/medjay.c
grep -nE "shm_open|mmap|PTHREAD_PROCESS_SHARED|TimerTimeout|posix_spawn" qnx/*.c
grep -nE "secpol" qnx/*.c Makefile qnx/imagen/*.build
```

## Status

| Item | Status |
|---|---|
| Toolchain | QNX SDP 8.0, `qcc -Vgcc_ntox86_64` and `-Vgcc_ntoaarch64le`, with the High Availability Manager package |
| Build | `make QNX=1 imagen` builds the 18 programs, the `intruso` test tool and the boot image without errors or warnings (30-11-2026, 03-12-2026 and 07-12-2026). `make QNX=1 imagen-segura` builds the same image with the enforced security policy (07-12-2026) |
| Target | QNX 8.0 x86_64 in QEMU, booted from our own `mkifs` image with `-kernel` |
| End-to-end runs in QEMU (03-12-2026) | Full mission with MAVLink; `matar-ia` (HAM restarts the AI in cruise); tourniquet incidents in `hemorragia20` (leak, slip, `SIGKILL` to the controller); `suplantacion` (GPS spoofing); `matar-vuelo`; `matar-radio`; `inhibicion` (jammed radio); ground station in manual mode (`medjay -m veto`) |
| End-to-end runs in QEMU (07-12-2026) | Learning image (`secpolgenerate`): `hemorragia20`, `matar-ia`, `matar-vuelo`, `matar-radio`, `arbol` and `suplantacion`. Enforcing image: one type per process, `intruso` refused on 5 of 7 connections, then `matar-ia` and `hemorragia20` complete with HAM restarts. Logs in [`docs/qemu/`](qemu) |
| Real-time figures | Measured with hardware virtualisation (WHPX, 07-12-2026): with both CPUs saturated for 20 s, the `SCHED_SPORADIC` tourniquet loop missed 0 of 8,260 cycles, 7.3 ms worst wake-up delay; at normal priority it froze for 19.98 s. See [Real-time scheduling](#real-time-scheduling). Earlier TCG figures (8 ms mean, 17 ms max) measured the emulator |
| Proprietary files | None in this repository. The boot image is built locally from the buildfile and the user's own SDP |

## Feature map

### Native message passing

| API | File:line | What it does |
|---|---|---|
| `name_attach()` | [`src/bus_qnx.c:141`](../software/src/bus_qnx.c#L141) | Every bus process registers `/dev/name/local/medjay_<piece>` |
| `name_attach()` | [`qnx/manguito.c:76`](../software/qnx/manguito.c#L76) | The cuff registers `medjay_manguito` |
| `MsgReceive()` | [`src/bus_qnx.c:100`](../software/src/bus_qnx.c#L100) | Receive thread of every bus process |
| `MsgReply()` | [`src/bus_qnx.c:109`](../software/src/bus_qnx.c#L109), [`:114`](../software/src/bus_qnx.c#L114), [`:118`](../software/src/bus_qnx.c#L118) | Immediate reply, so senders are never held |
| `MsgError()` | [`src/bus_qnx.c:110`](../software/src/bus_qnx.c#L110), [`:117`](../software/src/bus_qnx.c#L117), [`:119`](../software/src/bus_qnx.c#L119) | `ENOSYS`, `EINVAL`, `EAGAIN` (queue full) |
| Pulses, `ConnectDetach()` | [`src/bus_qnx.c:106`](../software/src/bus_qnx.c#L106), [`qnx/manguito.c:99`](../software/qnx/manguito.c#L99) | Clean up after `_PULSE_CODE_DISCONNECT` |
| `name_open()` | [`src/bus_qnx.c:184`](../software/src/bus_qnx.c#L184), [`qnx/comun.c:209`](../software/qnx/comun.c#L209), [`qnx/medjay.c:217`](../software/qnx/medjay.c#L217) | Open a connection by name, lazily |
| `MsgSend()` | [`src/bus_qnx.c:202`](../software/src/bus_qnx.c#L202) | Publish one message to one subscriber |
| Reconnect on restart | [`src/bus_qnx.c:204`](../software/src/bus_qnx.c#L204) | `name_close()` and retry once after a failed send |
| `MsgSend()` with reply data | [`qnx/comun.c:212`](../software/qnx/comun.c#L212) | Controller to cuff every 20 ms (`MG_LEER`, `MG_ESCRIBIR`) |
| Routing table | [`src/rutas.c`](../software/src/rutas.c) | Subscriber mask for each of the 30 message types |

**Tested:** every scenario in QEMU depends on it. On the PC the same pieces run over [`src/bus.c`](../software/src/bus.c) and pass the 65 tests.

### Resource managers

Two simulated devices are resource managers. The flight controller:

| API | File:line | What it does |
|---|---|---|
| `dispatch_create()` | [`qnx/pixhawk.c:215`](../software/qnx/pixhawk.c#L215) | Dispatch structure |
| `iofunc_func_init()` | [`qnx/pixhawk.c:221`](../software/qnx/pixhawk.c#L221) | Default POSIX handlers |
| `io_read` handler | [`qnx/pixhawk.c:159-172`](../software/qnx/pixhawk.c#L159-L172) | `read()` returns MAVLink v2 telemetry frames |
| `io_write` handler | [`qnx/pixhawk.c:174-193`](../software/qnx/pixhawk.c#L174-L193) | `write()` takes MAVLink v2 command frames, checks CRC |
| `iofunc_attr_init()` | [`qnx/pixhawk.c:224`](../software/qnx/pixhawk.c#L224) | Character device, mode 0666 |
| `resmgr_attach()` | [`qnx/pixhawk.c:225`](../software/qnx/pixhawk.c#L225) | Registers `/dev/pixhawk` in the path space |
| `dispatch_block()`, `dispatch_handler()` | [`qnx/pixhawk.c:231-236`](../software/qnx/pixhawk.c#L231-L236) | Server loop |
| Client side | [`qnx/vuelo.c:216`](../software/qnx/vuelo.c#L216) | Plain `open()`, `write()`, `read()` on `/dev/pixhawk`, as on a real serial port |

The LiDAR (1535 nm altimeter and 905 nm scanner):

| API | File:line | What it does |
|---|---|---|
| `dispatch_create()` | [`qnx/lidar.c:64`](../software/qnx/lidar.c#L64) | Dispatch structure |
| `iofunc_func_init()` | [`qnx/lidar.c:70-72`](../software/qnx/lidar.c#L70-L72) | Default POSIX handlers, with our own `read` and `write` |
| `io_read` handler | [`qnx/lidar.c:28-41`](../software/qnx/lidar.c#L28-L41) | `read()` returns one sample: the altimeter range, plus a scanner sweep if one was requested |
| Broken sensor | [`qnx/lidar.c:34`](../software/qnx/lidar.c#L34) | `read()` fails with `EIO`. The client gets no invented value |
| `io_write` handler | [`qnx/lidar.c:43-52`](../software/qnx/lidar.c#L43-L52) | `write("B")` requests a sweep for the next read |
| `iofunc_attr_init()` | [`qnx/lidar.c:73`](../software/qnx/lidar.c#L73) | Character device, mode 0666 |
| `resmgr_attach()` | [`qnx/lidar.c:74`](../software/qnx/lidar.c#L74) | Registers `/dev/lidar` |
| `dispatch_block()`, `dispatch_handler()` | [`qnx/lidar.c:80-85`](../software/qnx/lidar.c#L80-L85) | Server loop |
| Client side | [`qnx/buscador.c:14-22`](../software/qnx/buscador.c#L14-L22) | The LiDAR piece runs inside `buscador`: `open()`, `write("B")`, `read()` on `/dev/lidar` |

**Tested:** full missions in QEMU, `matar-vuelo` (the resource manager keeps running while the client is restarted). The MAVLink v2 encoder and decoder are checked byte for byte against `pymavlink` by 12 PC tests. On 07-12-2026, with the enforced policy, the QEMU log shows the LiDAR resource manager start, sweep and stop:

```text
[lidar          0.8 s] Listo en /dev/lidar: altímetro de 1535 nm y escáner de 905 nm (simulados)
[lidar        954.2 s] Barrido de 2 s a 905 nm: nada encima del herido, el cable baja limpio
[lidar       2474.7 s] Fin: 84 lecturas, 1 barridos del escáner
```

([`docs/qemu/2026-12-07-secpol-segura.txt`](qemu/2026-12-07-secpol-segura.txt), lines 80, 134 and 275.) On the PC, 7 tests cover the LiDAR, and the scenarios `arbol`, `arbol-sin-lidar` and `zanja` use it.

### Real-time scheduling

| API | File:line | What it does |
|---|---|---|
| `SCHED_SPORADIC` parameters | [`qnx/torniquete.c:122-140`](../software/qnx/torniquete.c#L122-L140) | Priority 50, budget 5 ms, period 20 ms, low priority 8, 5 replenishments |
| `pthread_attr_setschedpolicy(SCHED_SPORADIC)` | [`qnx/torniquete.c:137`](../software/qnx/torniquete.c#L137) | Tourniquet loop thread |
| Absolute periodic wake-up | [`qnx/torniquete.c:75`](../software/qnx/torniquete.c#L75) | `clock_nanosleep(TIMER_ABSTIME)`; the wake-up delay of each cycle is measured and reported in 5 bins |
| `SCHED_SPORADIC` parameters | [`qnx/vuelo.c:180-192`](../software/qnx/vuelo.c#L180-L192) | Flight loop thread, priority 45 |
| Absolute periodic wake-up | [`qnx/vuelo.c:141`](../software/qnx/vuelo.c#L141) | 50 Hz MAVLink loop |
| `SCHED_FIFO` load | [`qnx/carga.c:51`](../software/qnx/carga.c#L51) | One spinning thread per CPU at priority 20, between normal (10) and the loop (50) |
| Comparison switch | [`qnx/medjay.c`](../software/qnx/medjay.c) `-n` | Runs both loops without real-time scheduling, for the side-by-side test with `carga` |

**Tested:** the threads are created with these parameters in QEMU (the log prints "con SCHED_SPORADIC: prioridad 50, 5 ms garantizados cada 20 ms"). Load test with hardware virtualisation (WHPX), [`qnx/imagen/medir.sh`](../software/qnx/imagen/medir.sh), log in [`2026-12-07-tiempo-real-whpx.txt`](qemu/2026-12-07-tiempo-real-whpx.txt):

| Tourniquet loop, both CPUs saturated for 20 s by `carga` | Cycles | Missed | Wake-up delay |
|---|---|---|---|
| `SCHED_SPORADIC`, priority 50 | 8,260 | 0 | about 1 ms mean, 7.3 ms max |
| Normal priority (`medjay -n`) | 7,260 | 1 | froze for 19.98 s, the whole load |

The last line of each run, as the controller prints it:

```text
Fin. Retraso al despertar en 8260 ciclos: <50 µs 0 · <200 µs 0 · <1 ms 2213 · <5 ms 6046 · más 1. Máximo 7279 µs; perdidos 0
Fin. Retraso al despertar en 7260 ciclos: <50 µs 0 · <200 µs 0 · <1 ms 7081 · <5 ms 160 · más 19. Máximo 19983030 µs; perdidos 1
```

QNX would not boot under WHPX at first ("No system clock"). `make QNX=1 imagen-whpx` passes the clock frequencies to `startup-x86` with `-f`; a `sleep 60` in QNX then lasts 59.99 s on the host clock.

### High Availability Manager

| API | File:line | What it does |
|---|---|---|
| `ham_connect()` | [`qnx/medjay.c:199`](../software/qnx/medjay.c#L199) | Supervisor connects to HAM |
| `ham_attach()` | [`qnx/medjay.c:98`](../software/qnx/medjay.c#L98) | One entity per critical process, by pid |
| `ham_condition(CONDDEATH)` | [`qnx/medjay.c:100`](../software/qnx/medjay.c#L100) | Condition: the process died |
| `ham_action_restart()` | [`qnx/medjay.c:101`](../software/qnx/medjay.c#L101) | Action: restart with the full command line, re-armed after each restart |
| `ham_detach()`, `ham_disconnect()` | [`qnx/medjay.c:112-117`](../software/qnx/medjay.c#L112-L117) | Detach before shutdown so nothing is restarted |
| Fallback without HAM | [`qnx/medjay.c:242-258`](../software/qnx/medjay.c#L242-L258) | `waitpid()` loop respawns critical processes (`medjay -s`, or `make QNX=1 HAM=0`) |
| Link with `libham` | [`Makefile:68`](../software/Makefile#L68) | `-DCON_HAM -lham` for `medjay` only |
| HAM in the image | [`qnx/imagen/medjay.build:31`](../software/qnx/imagen/medjay.build#L31), [`:48`](../software/qnx/imagen/medjay.build#L48) | `ham &` at boot, `libham.so.2` |
| Real `SIGKILL` | [`qnx/escena.c:38`](../software/qnx/escena.c#L38) | The scene kills a process by name from the shared process table |

**Tested in QEMU:** `matar-ia` prints "Reiniciada por HAM" and the summary line "Reinicios de ia: 1 (HAM)"; `matar-vuelo`, `matar-radio` and the tourniquet kill in `hemorragia20` behave the same way. On 07-12-2026 the same restarts worked under the enforced security policy: `pidin` shows the restarted `ia` with `ia_t`, and neither run logs a failed type switch.

### Shared memory and state that survives a restart

| API | File:line | What it does |
|---|---|---|
| `shm_open()` + `mmap()` | [`qnx/comun.c:44-47`](../software/qnx/comun.c#L44-L47) | `/medjay_pids`: process table, start counts, mission clock |
| `PTHREAD_PROCESS_SHARED` mutex | [`qnx/comun.c:63`](../software/qnx/comun.c#L63) | Lock for the process table |
| `shm_open()` + `mmap()` | [`qnx/comun.c:116-119`](../software/qnx/comun.c#L116-L119) | `/medjay_mundo`: the simulated world, read only by simulated sensors |
| `shm_open()` + `mmap()` | [`qnx/comun.c:193-196`](../software/qnx/comun.c#L193-L196) | `/medjay_torniquete`: controller state |
| Restore after restart | [`qnx/torniquete.c:154-174`](../software/qnx/torniquete.c#L154-L174) | If the magic number is there and the cuff was active, keep the same target |
| `shm_open()` + `mmap()` | [`qnx/vuelo.c:207-213`](../software/qnx/vuelo.c#L207-L213) | `/medjay_vuelo`: last order sent to the Pixhawk |

**Tested:** `hemorragia20` in QEMU (the new controller logs "estaba apretando y sigue sin soltar") and the PC test "si cae el proceso 0,4 s, la presión baja menos de 5 mmHg".

### Kernel timeouts and the hardware watchdog

| API | File:line | What it does |
|---|---|---|
| `TimerTimeout(_NTO_TIMEOUT_RECEIVE)` | [`qnx/manguito.c:84`](../software/qnx/manguito.c#L84) | Bounded `MsgReceive()` so the cuff simulation advances even when nobody talks to it |
| Watchdog | [`qnx/manguito.c:32-38`](../software/qnx/manguito.c#L32-L38) | 100 ms without a write: pump off, valve closed |

**Tested:** `hemorragia20` in QEMU logs "El control lleva 100 ms sin hablar: paro la bomba y cierro la válvula" when the controller is killed.

### Security policies (secpol)

Each process runs with its own type. The policy only lets it connect to the processes it sends messages to in [`src/rutas.c`](../software/src/rutas.c). A compromised AI process cannot reach the flight process, the Pixhawk or the tourniquet.

| Item | File:line | What it does |
|---|---|---|
| `secpol_transition_type()` | [`qnx/comun.c:140`](../software/qnx/comun.c#L140) | Every program switches to its own type at start, before it opens channels or shared memory. Without a policy the call does nothing |
| Link with `libsecpol` | [`Makefile:87`](../software/Makefile#L87) | `-lsecpol` for every QNX program |
| Policy file | [`qnx/imagen/medjay.secpol`](../software/qnx/imagen/medjay.secpol) | Reviewed by hand from the learned policy. Each rule says why it exists; rules the learning runs did not need are marked "añadido" |
| Types | [`medjay.secpol:33-38`](../software/qnx/imagen/medjay.secpol#L33-L38) | `medjay_t` and one type per piece: `torniquete_t`, `vuelo_t`, `ia_t`, `lidar_t`... |
| `derive_type` from the supervisor | [`medjay.secpol:102-117`](../software/qnx/imagen/medjay.secpol#L102-L117) | `medjay` spawning `torniquete` gives `torniquete_t` |
| `derive_type` from HAM | [`medjay.secpol:74-78`](../software/qnx/imagen/medjay.secpol#L74-L78) | A process restarted by HAM gets the same type as the first time |
| `channel_connect` per type | [`medjay.secpol:158-162`](../software/qnx/imagen/medjay.secpol#L158-L162) | Example: `ia_t` may connect to `registro`, `mision`, `estacion` and `escena` only |
| `allow_attach` | [`medjay.secpol:121-125`](../software/qnx/imagen/medjay.secpol#L121-L125) | Only `pixhawk_t` may register `/dev/pixhawk`, and only `lidar_t` `/dev/lidar` |
| Learning image | [`qnx/imagen/arranque-generar.build:16`](../software/qnx/imagen/arranque-generar.build#L16) | `secpolgenerate` starts first, forbids nothing and records what each type does. `make QNX=1 imagen-generar` |
| Enforcing image | [`qnx/imagen/arranque-segura.build:13`](../software/qnx/imagen/arranque-segura.build#L13) | `secpolpush` is the first command of the startup script. `make QNX=1 imagen-segura` |
| `on -T` | [`qnx/imagen/arranque-segura.build:17-30`](../software/qnx/imagen/arranque-segura.build#L17-L30) | System services start with their own types: `slogger_t`, `devc_ser_t`, `pipe_t`, `ham_t`, `console_t` |
| Buildfile variants | [`Makefile:94-96`](../software/Makefile#L94-L96) | Both secpol images come from `medjay.build` with only the startup script replaced |
| `secpolcompile` | [`Makefile:99-101`](../software/Makefile#L99-L101) | Compiles the policy on the PC, without `-m`: once loaded it cannot change until reboot |
| `intruso` | [`qnx/intruso.c:36-50`](../software/qnx/intruso.c#L36-L50) | Test tool, not part of the mission. Switches to `ia_t` like the AI and tries to open 7 connections |

**Tested in QEMU (07-12-2026):**

- Learning image: six missions. The raw output of `cat /dev/secpolgenerate/policy` is in [`2026-12-07-politica-aprendida.txt`](qemu/2026-12-07-politica-aprendida.txt). It gave each piece two types, one when spawned by `medjay` and one when restarted by HAM. The reviewed policy has one.
- Enforcing image, [`2026-12-07-secpol-segura.txt`](qemu/2026-12-07-secpol-segura.txt). `pidin -f an_` shows one type per process (lines 22-48), including the `ia` restarted by HAM:

  ```text
     36877 proc/boot/torniquete      torniquete_t
     36878 proc/boot/vuelo           vuelo_t
     40986 proc/boot/ia              ia_t
  ```

  `intruso` is refused where the AI has no business (lines 49-58):

  ```text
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

  Then `matar-ia` ends with "Reinicios de ia: 1 (HAM)" (line 72) and `hemorragia20` with "Reinicios de torniquete: 1 (HAM)" (line 281).
- Normal image without a policy, [`2026-12-07-intruso-sin-politica.txt`](qemu/2026-12-07-intruso-sin-politica.txt): `intruso` opens all 7 connections and reports "la IA llega a sitios que no necesita".

The `pidin` lines above are shortened: the log pads the name column.

### Processes and boot

| Item | File:line | What it does |
|---|---|---|
| `posix_spawn()` / `posix_spawnp()` | [`qnx/medjay.c:56-57`](../software/qnx/medjay.c#L56-L57) | Supervisor starts every process |
| Boot image | [`qnx/imagen/medjay.build`](../software/qnx/imagen/medjay.build) | `startup-x86`, `procnto-smp-instr` ([line 17](../software/qnx/imagen/medjay.build#L17)), `slogger2`, `devc-ser8250`, `pipe`, `ham`, `ksh`, the 18 programs and `intruso` in `/proc/boot` ([lines 89-109](../software/qnx/imagen/medjay.build#L89-L109)) |
| `mkifs` | [`Makefile:90`](../software/Makefile#L90) | `make QNX=1 imagen` |
| Serial driver | [`qnx/imagen/medjay.build:26`](../software/qnx/imagen/medjay.build#L26) | Two 8250 UARTs: `/dev/ser1` console, `/dev/ser2` ground link |
| Raw serial line | [`qnx/estacion.c:282-285`](../software/qnx/estacion.c#L282-L285) | `open()`, `cfmakeraw()`, 115200 baud |
| QEMU launcher | [`qnx/imagen/qemu.py:62-65`](../software/qnx/imagen/qemu.py#L62-L65) | `-kernel medjay.ifs`, both serial ports on local TCP |
| QEMU acceleration | [`qnx/imagen/qemu.py:55-64`](../software/qnx/imagen/qemu.py#L55-L64) | `--acel tcg` (default, emulated CPU), `whpx` (Windows, with the `imagen-whpx` image) or `kvm` (Linux) |

**Tested:** booted in QEMU on 03-12-2026 and 07-12-2026; `medjay -h` lists every scenario in `src/casos.c`; ground station veto travelled from the browser through `/dev/ser2` and the drone's radio process to the mission.

## Not used yet

| Feature | Plan |
|---|---|
| Adaptive partitioning | Not available in QNX 8.0; `SCHED_SPORADIC` is used instead |
| Kernel event tracing | Plan: `tracelogger` during the loop to publish a latency histogram with hardware virtualisation or on hardware |
