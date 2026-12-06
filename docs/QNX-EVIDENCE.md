# QNX evidence

This page maps every QNX 8.0 feature MedJay uses to the exact lines that use it, and says how it was tested. All line numbers were checked with `grep -n` against this repository. To check them yourself:

```sh
cd software
grep -nE "MsgSend|MsgReceive|MsgReply|MsgError|name_attach|name_open" src/bus_qnx.c qnx/*.c
grep -nE "resmgr_attach|iofunc_|dispatch_" qnx/pixhawk.c
grep -nE "SCHED_SPORADIC|sched_ss_|SCHED_FIFO" qnx/*.c
grep -nE "ham_" qnx/medjay.c
grep -nE "shm_open|mmap|PTHREAD_PROCESS_SHARED|TimerTimeout|posix_spawn" qnx/*.c
```

## Status

| Item | Status |
|---|---|
| Toolchain | QNX SDP 8.0, `qcc -Vgcc_ntox86_64` and `-Vgcc_ntoaarch64le`, with the High Availability Manager package |
| Build | `make QNX=1 imagen` builds the 17 programs and the boot image without errors or warnings (30-11-2026 and 03-12-2026) |
| Target | QNX 8.0 x86_64 in QEMU, booted from our own `mkifs` image with `-kernel` |
| End-to-end runs in QEMU (03-12-2026) | Full mission with MAVLink; `matar-ia` (HAM restarts the AI in cruise); tourniquet incidents in `hemorragia20` (leak, slip, `SIGKILL` to the controller); `suplantacion` (GPS spoofing); `matar-vuelo`; `matar-radio`; `inhibicion` (jammed radio); ground station in manual mode (`medjay -m veto`) |
| Real-time figures | Not valid yet. The QEMU host had hardware virtualisation disabled, so QEMU emulated the CPU (TCG). Loop wake-up delay was 8 ms mean and 17 ms maximum, which measures emulation, not QNX |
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
| `name_open()` | [`src/bus_qnx.c:184`](../software/src/bus_qnx.c#L184), [`qnx/comun.c:200`](../software/qnx/comun.c#L200), [`qnx/medjay.c:209`](../software/qnx/medjay.c#L209) | Open a connection by name, lazily |
| `MsgSend()` | [`src/bus_qnx.c:202`](../software/src/bus_qnx.c#L202) | Publish one message to one subscriber |
| Reconnect on restart | [`src/bus_qnx.c:204`](../software/src/bus_qnx.c#L204) | `name_close()` and retry once after a failed send |
| `MsgSend()` with reply data | [`qnx/comun.c:203`](../software/qnx/comun.c#L203) | Controller to cuff every 20 ms (`MG_LEER`, `MG_ESCRIBIR`) |
| Routing table | [`src/rutas.c`](../software/src/rutas.c) | Subscriber mask for each of the 28 message types |

**Tested:** every scenario in QEMU depends on it. On the PC the same pieces run over [`src/bus.c`](../software/src/bus.c) and pass the 58 tests.

### Resource manager

| API | File:line | What it does |
|---|---|---|
| `dispatch_create()` | [`qnx/pixhawk.c:215`](../software/qnx/pixhawk.c#L215) | Dispatch structure |
| `iofunc_func_init()` | [`qnx/pixhawk.c:221`](../software/qnx/pixhawk.c#L221) | Default POSIX handlers |
| `io_read` handler | [`qnx/pixhawk.c:159-172`](../software/qnx/pixhawk.c#L159-L172) | `read()` returns MAVLink v2 telemetry frames |
| `io_write` handler | [`qnx/pixhawk.c:174-193`](../software/qnx/pixhawk.c#L174-L193) | `write()` takes MAVLink v2 command frames, checks CRC |
| `iofunc_attr_init()` | [`qnx/pixhawk.c:224`](../software/qnx/pixhawk.c#L224) | Character device, mode 0666 |
| `resmgr_attach()` | [`qnx/pixhawk.c:225`](../software/qnx/pixhawk.c#L225) | Registers `/dev/pixhawk` in the path space |
| `dispatch_block()`, `dispatch_handler()` | [`qnx/pixhawk.c:231-236`](../software/qnx/pixhawk.c#L231-L236) | Server loop |
| Client side | [`qnx/vuelo.c`](../software/qnx/vuelo.c) | Plain `open()`, `write()`, `read()` on `/dev/pixhawk`, as on a real serial port |

**Tested:** full missions in QEMU, `matar-vuelo` (the resource manager keeps running while the client is restarted). The MAVLink v2 encoder and decoder are checked byte for byte against `pymavlink` by 12 PC tests.

### Real-time scheduling

| API | File:line | What it does |
|---|---|---|
| `SCHED_SPORADIC` parameters | [`qnx/torniquete.c:119-137`](../software/qnx/torniquete.c#L119-L137) | Priority 50, budget 5 ms, period 20 ms, low priority 8, 5 replenishments |
| `pthread_attr_setschedpolicy(SCHED_SPORADIC)` | [`qnx/torniquete.c:134`](../software/qnx/torniquete.c#L134) | Tourniquet loop thread |
| Absolute periodic wake-up | [`qnx/torniquete.c:74`](../software/qnx/torniquete.c#L74) | `clock_nanosleep(TIMER_ABSTIME)`; the wake-up delay of each cycle is measured and reported in 5 bins |
| `SCHED_SPORADIC` parameters | [`qnx/vuelo.c:180-192`](../software/qnx/vuelo.c#L180-L192) | Flight loop thread, priority 45 |
| Absolute periodic wake-up | [`qnx/vuelo.c:141`](../software/qnx/vuelo.c#L141) | 50 Hz MAVLink loop |
| `SCHED_FIFO` load | [`qnx/carga.c:51`](../software/qnx/carga.c#L51) | One spinning thread per CPU at priority 20, between normal (10) and the loop (50) |
| Comparison switch | [`qnx/medjay.c`](../software/qnx/medjay.c) `-n` | Runs both loops without real-time scheduling, for the side-by-side test with `carga` |

**Tested:** the threads are created with these parameters in QEMU (the log prints "con SCHED_SPORADIC: prioridad 50, 5 ms garantizados cada 20 ms"). The latency comparison under load still has to be done with KVM or on hardware.

### High Availability Manager

| API | File:line | What it does |
|---|---|---|
| `ham_connect()` | [`qnx/medjay.c:195`](../software/qnx/medjay.c#L195) | Supervisor connects to HAM |
| `ham_attach()` | [`qnx/medjay.c:96`](../software/qnx/medjay.c#L96) | One entity per critical process, by pid |
| `ham_condition(CONDDEATH)` | [`qnx/medjay.c:98`](../software/qnx/medjay.c#L98) | Condition: the process died |
| `ham_action_restart()` | [`qnx/medjay.c:99`](../software/qnx/medjay.c#L99) | Action: restart with the full command line, re-armed after each restart |
| `ham_detach()`, `ham_disconnect()` | [`qnx/medjay.c:110-115`](../software/qnx/medjay.c#L110-L115) | Detach before shutdown so nothing is restarted |
| Fallback without HAM | [`qnx/medjay.c:234-249`](../software/qnx/medjay.c#L234-L249) | `waitpid()` loop respawns critical processes (`medjay -s`, or `make QNX=1 HAM=0`) |
| Link with `libham` | [`Makefile:64`](../software/Makefile#L64) | `-DCON_HAM -lham` for `medjay` only |
| HAM in the image | [`qnx/imagen/medjay.build:31`](../software/qnx/imagen/medjay.build#L31), [`:48`](../software/qnx/imagen/medjay.build#L48) | `ham &` at boot, `libham.so.2` |
| Real `SIGKILL` | [`qnx/escena.c:38`](../software/qnx/escena.c#L38) | The scene kills a process by name from the shared process table |

**Tested in QEMU:** `matar-ia` prints "Reiniciada por HAM" and the summary line "Reinicios de ia: 1 (HAM)"; `matar-vuelo`, `matar-radio` and the tourniquet kill in `hemorragia20` behave the same way.

### Shared memory and state that survives a restart

| API | File:line | What it does |
|---|---|---|
| `shm_open()` + `mmap()` | [`qnx/comun.c:43-46`](../software/qnx/comun.c#L43-L46) | `/medjay_pids`: process table, start counts, mission clock |
| `PTHREAD_PROCESS_SHARED` mutex | [`qnx/comun.c:62`](../software/qnx/comun.c#L62) | Lock for the process table |
| `shm_open()` + `mmap()` | [`qnx/comun.c:115-118`](../software/qnx/comun.c#L115-L118) | `/medjay_mundo`: the simulated world, read only by simulated sensors |
| `shm_open()` + `mmap()` | [`qnx/comun.c:182-190`](../software/qnx/comun.c#L182-L190) | `/medjay_torniquete`: controller state |
| Restore after restart | [`qnx/torniquete.c:151-171`](../software/qnx/torniquete.c#L151-L171) | If the magic number is there and the cuff was active, keep the same target |
| `shm_open()` + `mmap()` | [`qnx/vuelo.c:207-213`](../software/qnx/vuelo.c#L207-L213) | `/medjay_vuelo`: last order sent to the Pixhawk |

**Tested:** `hemorragia20` in QEMU (the new controller logs "estaba apretando y sigue sin soltar") and the PC test "si cae el proceso 0,4 s, la presión baja menos de 5 mmHg".

### Kernel timeouts and the hardware watchdog

| API | File:line | What it does |
|---|---|---|
| `TimerTimeout(_NTO_TIMEOUT_RECEIVE)` | [`qnx/manguito.c:84`](../software/qnx/manguito.c#L84) | Bounded `MsgReceive()` so the cuff simulation advances even when nobody talks to it |
| Watchdog | [`qnx/manguito.c:32-38`](../software/qnx/manguito.c#L32-L38) | 100 ms without a write: pump off, valve closed |

**Tested:** `hemorragia20` in QEMU logs "El control lleva 100 ms sin hablar: paro la bomba y cierro la válvula" when the controller is killed.

### Processes and boot

| Item | File:line | What it does |
|---|---|---|
| `posix_spawn()` / `posix_spawnp()` | [`qnx/medjay.c:54-55`](../software/qnx/medjay.c#L54-L55) | Supervisor starts every process |
| Boot image | [`qnx/imagen/medjay.build`](../software/qnx/imagen/medjay.build) | `startup-x86`, `procnto-smp-instr` ([line 17](../software/qnx/imagen/medjay.build#L17)), `slogger2`, `devc-ser8250`, `pipe`, `ham`, `ksh` and the 17 programs in `/proc/boot` |
| `mkifs` | [`Makefile:86`](../software/Makefile#L86) | `make QNX=1 imagen` |
| Serial driver | [`qnx/imagen/medjay.build:26`](../software/qnx/imagen/medjay.build#L26) | Two 8250 UARTs: `/dev/ser1` console, `/dev/ser2` ground link |
| Raw serial line | [`qnx/estacion.c:178-181`](../software/qnx/estacion.c#L178-L181) | `open()`, `cfmakeraw()`, 115200 baud |
| QEMU launcher | [`qnx/imagen/qemu.py:58-61`](../software/qnx/imagen/qemu.py#L58-L61) | `-kernel medjay.ifs`, both serial ports on local TCP |

**Tested:** booted in QEMU on 03-12-2026; `medjay -h` lists the 24 scenarios; ground station veto travelled from the browser through `/dev/ser2` and the drone's radio process to the mission.

## Not used yet

| Feature | Plan |
|---|---|
| Security policies (`secpol`) | `libsecpol.so.1` is in the image ([line 50](../software/qnx/imagen/medjay.build#L50)) but no policy is compiled. Plan: one type per process, allowed to reach only the channels in `src/rutas.c` |
| Adaptive partitioning | Not available in QNX 8.0; `SCHED_SPORADIC` is used instead |
| Kernel event tracing | Plan: `tracelogger` during the loop to publish a latency histogram on KVM or hardware |
