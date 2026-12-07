# MedJay 2.0 software architecture

This document describes the flight software in [`software/`](../software): the processes, the messages they exchange, their timing and what happens when something fails. File references point to the code; identifiers are in Spanish, so a [glossary](#glossary) closes the document.

## One code base, two builds

The mission logic lives in portable C11 modules under [`software/src/`](../software/src) ("pieces", *piezas*). Each piece only talks to the others through a small publish and subscribe interface ([`include/bus.h`](../software/include/bus.h)) and never calls another piece directly. Two implementations of that interface give two builds of the same code:

| Build | Bus implementation | Processes | Used for |
|---|---|---|---|
| PC (`make`, GCC on Windows, Linux or macOS) | [`src/bus.c`](../software/src/bus.c): an in-memory queue | One program, `sim_mision`, plus the test runner `pruebas` | The 65 tests, the 27 scenarios, CI |
| QNX 8.0 (`make QNX=1 procesos`, `qcc`) | [`src/bus_qnx.c`](../software/src/bus_qnx.c): `MsgSend`/`MsgReceive` | 18 programs, one per piece plus supervisor, simulated hardware and a load generator | QEMU and, later, the drone |

The QNX `main()` of each process is a thin wrapper in [`software/qnx/`](../software/qnx) that opens the bus, connects its piece and loops. The tourniquet and flight wrappers add the real-time threads.

## Processes

`medjay` starts 16 processes for each mission. `carga` is started by hand to load the CPU. That makes 18 programs, all packed in the boot image. The image also holds `intruso`, a test tool for the [security policy](#security-policy-secpol) that is not part of the mission.

| Process | Role | Scheduling | Restarted by HAM | QNX features | Source |
|---|---|---|---|---|---|
| `medjay` | Supervisor: spawns everything for one scenario, registers critical processes with HAM, prints the summary | default (10) | no | `posix_spawn`, HAM client API, shared memory | [`qnx/medjay.c`](../software/qnx/medjay.c) |
| `manguito` | Simulated cuff hardware: pump, valve, pressure sensor. Stops the pump and closes the valve if the controller is silent for 100 ms | default | no | `name_attach`, `TimerTimeout`, `MsgReceive` | [`qnx/manguito.c`](../software/qnx/manguito.c) |
| `pixhawk` | Simulated flight controller (Pixhawk with PX4) running the wing's energy model | default | no | resource manager on `/dev/pixhawk` | [`qnx/pixhawk.c`](../software/qnx/pixhawk.c) |
| `lidar` | Simulated LiDAR: 1535 nm altimeter and 905 nm scanner. `read()` gives a sample, `write("B")` requests a sweep, `read()` fails with `EIO` when the sensor is broken | default | no | resource manager on `/dev/lidar` | [`qnx/lidar.c`](../software/qnx/lidar.c) |
| `registro` | Black box: every event chained with SHA-256 in `/dev/shmem/medjay_caja_negra.log`. `registro -v` verifies a file | default | no | message passing | [`qnx/registro.c`](../software/qnx/registro.c) |
| `torniquete` | Tourniquet controller: PI loop at 50 Hz. Only a medic's signed order can loosen it | loop thread `SCHED_SPORADIC`, priority 50, budget 5 ms every 20 ms, low priority 8 | yes | sporadic scheduling, shared memory state, `MsgSend` to the cuff | [`qnx/torniquete.c`](../software/qnx/torniquete.c) |
| `vuelo` | Onboard computer side of the flight link: turns mission orders into MAVLink v2, reads telemetry | loop thread `SCHED_SPORADIC`, priority 45, same budget | yes | sporadic scheduling, `open`/`read`/`write` on the resource manager, shared memory | [`qnx/vuelo.c`](../software/qnx/vuelo.c) |
| `radio` | Link with the command post: jamming, queue of uplinked orders, IFF | default | yes | message passing | [`qnx/radio.c`](../software/qnx/radio.c) |
| `ia` | Proposes the MARCH kit from vital signs and asks over the speaker where the wound is | default | yes | message passing | [`qnx/ia.c`](../software/qnx/ia.c) |
| `navegacion` | Compares GPS with visual odometry. Detects spoofing, falls back to visual navigation or dead reckoning | default | yes | message passing | [`qnx/navegacion.c`](../software/qnx/navegacion.c) |
| `buscador` | Thermal camera at 8.5 Hz in the last metres, UWB beacon with a one-time challenge, and the LiDAR piece: real height and a clear gap for the cable | default | no | message passing, `open`/`read`/`write` on `/dev/lidar` | [`qnx/buscador.c`](../software/qnx/buscador.c) |
| `cofre` | Winch (20 m at 0.5 m/s, 0.2 m/s in the last 2 m when the height is known; snag and retry, retracts after 3 snags) and plasma temperature | default | no | message passing | [`qnx/cofre.c`](../software/qnx/cofre.c) |
| `aviso` | Verifies the 20-byte alert: signature, replay counter, revoked monitors | default | no | message passing | [`qnx/aviso.c`](../software/qnx/aviso.c) |
| `mision` | Mission state machine | default | no | message passing | [`qnx/mision.c`](../software/qnx/mision.c) |
| `estacion` | Bridge to the ground station: JSON lines over `/dev/ser2` | default | no | serial driver `devc-ser8250` | [`qnx/estacion.c`](../software/qnx/estacion.c) |
| `monitor` | Simulated soldier wrist monitor and UWB beacon | default | no | message passing | [`qnx/monitor.c`](../software/qnx/monitor.c) |
| `escena` | Simulated outside world: command post, medic, buddy, enemy, air defence. Sends real `SIGKILL` for the fault demos | default | no | `kill`, shared memory | [`qnx/escena.c`](../software/qnx/escena.c) |
| `carga` | CPU load: one spinning `SCHED_FIFO` thread per CPU at priority 20 | `SCHED_FIFO` 20 | no | `SCHED_FIFO` | [`qnx/carga.c`](../software/qnx/carga.c) |
| `intruso` | Test tool, not started by `medjay`: switches to the AI's type `ia_t` and tries to open connections it should not have | default | no | `secpol_transition_type`, `name_open`, `open` | [`qnx/intruso.c`](../software/qnx/intruso.c) |

Shared helpers for all QNX processes (mission clock, process table, shared world, cuff client) are in [`qnx/comun.c`](../software/qnx/comun.c) and [`qnx/comun.h`](../software/qnx/comun.h).

### Start-up order

[`qnx/medjay.c`](../software/qnx/medjay.c) starts the processes in three steps so that nobody misses the first message:

1. Hardware and black box: `manguito`, `pixhawk`, `lidar`, `registro`. It waits up to 3 s until `medjay_manguito` answers `name_open()` and `/dev/pixhawk` exists.
2. Critical processes, each registered with HAM right after it starts: `torniquete`, `vuelo`, `radio`, `ia`, `navegacion`.
3. The rest: `buscador`, `cofre`, `aviso`, `mision`, `estacion`, `escena`, and after 0.3 s the `monitor`, whose alert starts the mission.

When `escena` ends, `medjay` detaches HAM first (so nothing is restarted during shutdown), asks each piece to exit through the bus, sends `SIGTERM` to the Pixhawk and the LiDAR, kills what remains, removes the shared memory objects and prints the summary.

```mermaid
sequenceDiagram
    autonumber
    participant M as medjay
    participant H as HAM
    participant HW as manguito, pixhawk, lidar, registro
    participant C as torniquete, vuelo, radio, ia, navegacion
    participant R as buscador, cofre, aviso, mision, estacion, escena
    participant S as monitor
    M->>M: create /medjay_pids and /medjay_mundo
    M->>H: ham_connect()
    M->>HW: posix_spawn
    M->>HW: name_open("medjay_manguito"), wait for /dev/pixhawk
    M->>C: posix_spawn
    M->>H: ham_attach + CONDDEATH + restart action, per process
    M->>R: posix_spawn
    M->>S: posix_spawn after 0.3 s
    S-->>R: MSG_AVISO (20-byte alert)
```

## The message bus

### How a message travels on QNX

[`src/bus_qnx.c`](../software/src/bus_qnx.c):

- **Registration.** `bus_abrir("vuelo")` calls `name_attach(NULL, "medjay_vuelo", 0)`, which creates a channel and the entry `/dev/name/local/medjay_vuelo`, and starts the receive thread.
- **Receive thread.** It only calls `MsgReceive()`, puts the message in a local queue and answers with `MsgReply()` at once (or `MsgError(EAGAIN)` if the queue is full). Because this thread never sends, two processes that publish to each other cannot deadlock on a send-blocked cycle. Pulses (for example `_PULSE_CODE_DISCONNECT`) and `_IO_CONNECT` from `name_open()` are handled in the same loop.
- **Publish.** `bus_publicar()` looks up the subscriber bit mask of the message type in [`src/rutas.c`](../software/src/rutas.c) and does one `MsgSend()` per subscriber. Connections are opened lazily with `name_open()` and cached.
- **Restarts.** If `MsgSend()` fails because the receiver died and was restarted, the cached connection is closed, reopened by name and the send is retried once. A missing receiver is retried at most once per second.
- **Dispatch.** The piece's own thread calls `bus_esperar()` or `bus_repartir()` to run the subscribed callbacks from the local queue. Callbacks always run on the piece's thread, never on the receive thread.

On the PC, [`src/bus.c`](../software/src/bus.c) offers the same calls over one in-memory queue, so the pieces do not know which build they are in.

### Message types

30 types are declared in [`include/mensajes.h`](../software/include/mensajes.h). Subscribers come from the routing table in [`src/rutas.c`](../software/src/rutas.c); `estacion` subscribes to everything it receives so that the ground station sees the whole mission.

| Message | Publisher | Subscribers | Content |
|---|---|---|---|
| `MSG_CONSTANTES` | monitor | mision, ia, estacion | Vital signs |
| `MSG_AVISO` | monitor (escena when replaying) | aviso, escena | The 20-byte LoRa alert, encrypted and signed |
| `MSG_AVISO_VALIDO` | aviso | mision, ia, escena, estacion | Verified and decrypted alert |
| `MSG_VETO` | radio (from command post) | mision | Veto during the 30 s countdown |
| `MSG_KIT_PROPUESTO` | ia | mision, escena, estacion | MARCH items and urgency |
| `MSG_KIT_CONFIRMADO` | radio (from medic) | mision | Medic confirms the kit |
| `MSG_COFRE_EN_SUELO` | mision | escena, estacion | Kit is on the ground |
| `MSG_ORDEN_TORNIQUETE` | escena (buddy) | torniquete, monitor, estacion | Inflate the cuff |
| `MSG_PRESION` | torniquete | estacion | Cuff pressure, target, alarms |
| `MSG_ESTADO_MISION` | mision | escena, radio, ia, buscador, estacion | Mission phase |
| `MSG_ORDEN_VUELO` | mision, navegacion | vuelo | Take off, go to, hover, land, navigation source |
| `MSG_TELEMETRIA` | vuelo | mision, navegacion, radio, buscador, cofre, estacion | Position, altitude, speed, energy, power |
| `MSG_SENSORES_NAV` | vuelo | navegacion | Raw GPS and camera fix |
| `MSG_NAVEGACION` | navegacion | mision, estacion | Navigation mode, uncertainty, spoofing flag |
| `MSG_SUBIDA` | estacion, escena | radio | Anything uplinked from the ground |
| `MSG_ENLACE` | radio | mision, estacion | Link state, queued orders, LoRa air time |
| `MSG_REVOCAR` | radio (from command post) | aviso, mision | Revoke a captured monitor |
| `MSG_AUTORIZA_DESINFLAR` | radio (from medic) | torniquete | Signed order to loosen the tourniquet |
| `MSG_PREGUNTA` | ia | escena, estacion | Question over the speaker |
| `MSG_RESPUESTA` | escena | ia, mision, estacion | Where the wound is |
| `MSG_BUSQUEDA` | mision | buscador | Start or stop the search |
| `MSG_BALIZA_RETO` | buscador | monitor | One-time UWB challenge |
| `MSG_BALIZA_RESPUESTA` | monitor | buscador | Signed answer |
| `MSG_LOCALIZADO` | buscador | mision, estacion | Casualty found: beacon verified, humanitarian, or nobody |
| `MSG_ORDEN_COFRE` | mision | cofre | Lower or raise the winch |
| `MSG_COFRE` | cofre | mision, estacion | Winch state, cable tension, plasma temperature |
| `MSG_EVENTO` | every piece | registro, estacion | One line for the black box |
| `MSG_IFF` | radio | escena | Identification for friendly air defence |
| `MSG_HUECO_PEDIR` | mision | buscador (LiDAR piece) | Casualty position: look for a clear gap for the cable |
| `MSG_LIDAR` | buscador (LiDAR piece) | mision, cofre, estacion | Height above what is below, the gap found (over the casualty, beside it, none), its distance and the scanner's emission time |

### Other channels

| Channel | Between | Protocol |
|---|---|---|
| `medjay_manguito` | torniquete, escena, medjay to manguito | Direct `MsgSend()` with reply: `MG_LEER`, `MG_ESCRIBIR`, `MG_INCIDENCIA`, `MG_ESTADO`, `MG_SALIR` ([`qnx/manguito.h`](../software/qnx/manguito.h)) |
| `/dev/pixhawk` | vuelo to pixhawk | MAVLink v2 frames through `write()` and `read()`: `HEARTBEAT`, `COMMAND_LONG`, `SET_POSITION_TARGET_GLOBAL_INT` down; `HEARTBEAT`, `GLOBAL_POSITION_INT`, `GPS_RAW_INT`, `BATTERY_STATUS`, `EXTENDED_SYS_STATE`, `COMMAND_ACK` up ([`src/mavlink.c`](../software/src/mavlink.c)) |
| `/dev/lidar` | buscador to lidar | `read()` returns one `lidar_muestra_t` ([`include/lidar.h`](../software/include/lidar.h)); `write("B")` asks for a scanner sweep in the next read; `EIO` when the sensor is broken |
| `/dev/ser2` | estacion to the PC | One JSON object per line at 115200 baud; QEMU exposes it on `127.0.0.1:5556` and [`estacion/servidor.py`](../estacion/servidor.py) serves it on `http://127.0.0.1:8080` |
| `/dev/shmem/medjay_pids` | all | Process table: name, pid, start count, mission clock. Process-shared mutex |
| `/dev/shmem/medjay_mundo` | simulated sensors | The simulated world: true position, casualty, GPS spoofing, jamming |
| `/dev/shmem/medjay_torniquete` | torniquete | Controller state that survives a restart |
| `/dev/shmem/medjay_vuelo` | vuelo | Last order sent to the Pixhawk |

```mermaid
flowchart TB
    subgraph QNX["QNX 8.0 (QEMU)"]
        torniquete -- "MsgSend, 50 Hz" --> manguito
        vuelo -- "write: MAVLink orders" --> pixhawkrm["/dev/pixhawk"]
        pixhawkrm -- "read: MAVLink telemetry" --> vuelo
        pixhawkrm --- pixhawk
        buscador -- "write B: sweep" --> lidarrm["/dev/lidar"]
        lidarrm -- "read: height and sweep" --> buscador
        lidarrm --- lidar
        estacion --- ser2["/dev/ser2<br/>devc-ser8250"]
        torniquete --- shmtq[("/dev/shmem/medjay_torniquete")]
        vuelo --- shmv[("/dev/shmem/medjay_vuelo")]
        registro --- box[("/dev/shmem/medjay_caja_negra.log")]
    end
    ser2 -- "tcp 127.0.0.1:5556" --> servidor["estacion/servidor.py"]
    servidor -- "http://127.0.0.1:8080" --> browser["Browser: command post and medic"]
```

## LiDAR in the last metres

The drone hovers at 20 m and lowers the kit on a cable. Two things can go wrong: the ground is not where the drone thinks (a ditch, a slope), or branches and wires hang over the casualty and catch the cable. The LiDAR handles both. Code: [`src/lidar.c`](../software/src/lidar.c), [`include/lidar.h`](../software/include/lidar.h); on QNX the piece runs inside `buscador` and reads the resource manager [`qnx/lidar.c`](../software/qnx/lidar.c).

| Sensor | Model | When it is on | Why |
|---|---|---|---|
| Altimeter, 1535 nm, pointing down | laser rangefinder class, 14 to 33 g | below 45 m, from arrival to delivery | Real height above what is below. 1535 nm is eye-safe and outside what Gen 3 night-vision goggles see (cut-off around 900 to 940 nm) |
| Scanner, 905 nm, tilted down | modelled on the LightWare SF45/B: 58 g, 50 m range | one 2 s sweep before the kit is lowered | Height of everything around the delivery point. 905 nm is at the edge of what those goggles see, so it is used as little as possible |

The flow on QNX:

1. `mision` reaches the casualty and publishes `MSG_HUECO_PEDIR` with the casualty position.
2. The LiDAR piece in `buscador` writes `"B"` to `/dev/lidar` and reads one sample with the sweep.
3. It looks for the nearest clear point with 1.5 m free around it, at most 8 m from the casualty. It publishes `MSG_LIDAR`: clear over the casualty, a gap beside it, or no gap.
4. If the gap is beside the casualty, `mision` moves the drone over it. The buddy picks up the kit a few metres away.
5. `cofre` lowers the kit. With the altimeter height it slows to 0.2 m/s in the last 2 m.

If the LiDAR does not answer, `mision` waits 15 s and lowers the kit without checking. After 3 snags the winch gives up and retracts the kit: a kit hanging in a tree helps nobody. Each sweep is logged in the black box ("Barrido de 2 s a 905 nm ..."), and `buscador` prints the total scanner emission time at the end of the mission. The point cloud stays on board and is discarded.

```mermaid
sequenceDiagram
    participant M as mision
    participant B as buscador (LiDAR piece)
    participant L as lidar (/dev/lidar)
    participant C as cofre
    M->>B: MSG_HUECO_PEDIR (casualty position)
    B->>L: write("B")
    B->>L: read()
    L-->>B: height + 2 s sweep
    B->>M: MSG_LIDAR: gap beside, 6 m
    M->>M: move over the gap
    B->>C: MSG_LIDAR: height, every 0.5 s
    M->>C: MSG_ORDEN_COFRE: lower
    Note over C: 0.5 m/s, then 0.2 m/s in the last 2 m
```

Scenarios: `arbol`, `arbol-sin-lidar` and `zanja` in [SCENARIOS.md](SCENARIOS.md#finding-the-casualty-and-delivering).

## Timing

| What | Value | Where |
|---|---|---|
| Tourniquet loop | 50 Hz (20 ms), absolute `clock_nanosleep` | [`qnx/torniquete.c`](../software/qnx/torniquete.c) |
| Tourniquet CPU guarantee | `SCHED_SPORADIC` priority 50, budget 5 ms per 20 ms, low priority 8, max 5 replenishments | [`qnx/torniquete.c`](../software/qnx/torniquete.c) |
| Flight loop | 50 Hz, `SCHED_SPORADIC` priority 45, same budget | [`qnx/vuelo.c`](../software/qnx/vuelo.c) |
| Telemetry on the bus | 5 Hz | [`qnx/vuelo.c`](../software/qnx/vuelo.c) |
| Cuff watchdog | 100 ms without a write from the controller | [`qnx/manguito.h`](../software/qnx/manguito.h) |
| Pixhawk silence alarm | no `HEARTBEAT` for 3 s | [`qnx/vuelo.c`](../software/qnx/vuelo.c) |
| Veto window | 30 s | [`src/mision.c`](../software/src/mision.c) |
| Kit confirmation | up to 90 s, then the drone acts on its own | [`src/mision.c`](../software/src/mision.c) |
| Alert air time | 56.6 ms for 20 bytes, LoRa SF7, 125 kHz (Semtech formula) | [`src/enlace.c`](../software/src/enlace.c) |
| Thermal camera | 8.5 Hz, last metres only | [`src/buscador.c`](../software/src/buscador.c) |
| LiDAR altimeter | on below 45 m from arrival to delivery, published every 0.5 s | [`src/lidar.c`](../software/src/lidar.c) |
| LiDAR scanner | one 2 s sweep before the kit is lowered | [`src/lidar.c`](../software/src/lidar.c) |
| LiDAR silent | 15 s, then the kit is lowered without checking | [`src/mision.c`](../software/src/mision.c) |
| Winch | 0.5 m/s down, 0.2 m/s in the last 2 m when the height is known, 1 m/s up | [`src/cofre.c`](../software/src/cofre.c) |
| Mission clock | accelerated ×10 by default (`medjay -x`), the tourniquet always runs in real time | [`qnx/comun.c`](../software/qnx/comun.c) |

All processes share the mission start time and speed through `MEDJAY_T0_NS` and `MEDJAY_VELOCIDAD`, so event times agree across processes. A process restarted by HAM does not inherit that environment; it reads the clock back from the process table in shared memory (`/medjay_pids`).

**Measured latency (07-12-2026).** QNX 8.0 in QEMU with hardware virtualisation (WHPX) on a Ryzen 5 5600X desktop. [`qnx/imagen/medir.sh`](../software/qnx/imagen/medir.sh) runs `hemorragia40`, waits for the cuff to be inflated and saturates both CPUs for 20 s with `carga` (`SCHED_FIFO` threads at priority 20), then repeats with `medjay -n`.

| Tourniquet loop, both CPUs saturated for 20 s by `carga` | Cycles | Missed | Wake-up delay |
|---|---|---|---|
| `SCHED_SPORADIC`, priority 50 | 8,260 | 0 | about 1 ms mean, 7.3 ms max |
| Normal priority (`medjay -n`) | 7,260 | 1 | froze for 19.98 s, the whole load |

The mean of about 1 ms matches QNX's default 1 ms clock tick. A Windows host with a hypervisor is not a real-time platform, so the worst case has to be measured again on the drone's hardware. Under CPU emulation (TCG) the delays were 8 to 9 ms mean and 17 ms max: that is QEMU, not QNX. [Log](qemu/2026-12-07-tiempo-real-whpx.txt).

## Mission state machine

[`src/mision.c`](../software/src/mision.c):

```mermaid
stateDiagram-v2
    [*] --> espera
    espera --> veto: valid alert and enough energy
    espera --> rechazada: not enough energy
    veto --> vetada: command post vetoes
    veto --> despegue: 30 s without veto
    despegue --> transicion_ida
    transicion_ida --> crucero_ida
    crucero_ida --> llegada: over the casualty
    llegada --> confirmacion: beacon verified, kit proposed
    llegada --> transicion_vuelta: humanitarian mode or nobody found
    confirmacion --> entrega: medic confirms, or 90 s pass
    entrega --> transicion_vuelta: kit on the ground
    transicion_vuelta --> crucero_vuelta
    crucero_vuelta --> aterrizaje
    aterrizaje --> fin
    crucero_ida --> transicion_vuelta: abort (energy, navigation, revoked monitor)
    vetada --> [*]
    rechazada --> [*]
    fin --> [*]
```

## Failure handling

| Failure | Detection | Reaction | Shown in |
|---|---|---|---|
| A critical process dies (`torniquete`, `vuelo`, `radio`, `ia`, `navegacion`) | HAM death condition (`CONDDEATH`) | HAM runs the restart action with the full command line. Without HAM (`medjay -s`), the supervisor's `waitpid()` loop respawns it | `matar-ia`, `matar-radio`, `matar-vuelo`, `hemorragia20` |
| Tourniquet controller dies while squeezing | Cuff watchdog: 100 ms without `MG_ESCRIBIR` | `manguito` stops the pump and closes the valve; pressure only drops by the leak. The restarted controller reads `/medjay_torniquete` and keeps the target | `hemorragia20` on QNX (kill 45 s after the cuff is on) |
| Flight process dies | HAM | The Pixhawk keeps executing the last order. The restarted `vuelo` reads the last order from `/medjay_vuelo` and resumes telemetry | `matar-vuelo` |
| Radio process dies | HAM | The mission continues with what is loaded. Queued uplink orders are lost and the command post repeats them | `matar-radio` |
| AI process dies | HAM | It comes back without memory, asks again where the wound is and the mission delivers | `matar-ia` |
| A receiver restarts between two messages | `MsgSend()` fails on the old connection | Reconnect by name and retry once | all kill scenarios |
| Receiver queue full | `MsgError(EAGAIN)` | The send is dropped, not retried, so a slow process cannot block a fast one | |
| Pixhawk silent | No `HEARTBEAT` for 3 s | Alarm in the black box and the ground station | |
| Radio jammed | Link state from `radio` | Orders wait in a queue (dropped after 10 min); the drone continues and acts without the medic after 90 s | `inhibicion` |
| GPS spoofed | GPS and camera disagree by 100 m for 3 s | Switch to visual navigation and tell the Pixhawk | `suplantacion` |
| No GPS and no camera | Navigation mode | Dead reckoning; abort when uncertainty exceeds 300 m | `noche-sin-gps` |
| Branches or wires over the casualty | LiDAR scanner sweep | Move to the nearest clear gap with 1.5 m free, at most 8 m away | `arbol` |
| Casualty in a ditch | LiDAR altimeter | Lower to the measured height, 0.2 m/s in the last 2 m | `zanja` |
| Winch cable snags | Cable tension | Stop, raise 2 m, retry. After 3 snags retract the kit and return | `enganche`, `arbol-sin-lidar` |
| LiDAR broken | `read()` on `/dev/lidar` fails with `EIO` | No invented height. After 15 s the kit is lowered without checking | `arbol-sin-lidar` |
| A process tries to reach a channel it does not use | Security policy (`secpol`) | The kernel refuses the connection: "Operation not permitted" | `intruso` on the secure image |
| Forged, replayed or revoked alert | HMAC, counter, revocation list | Rejected; a revoked monitor in flight aborts the mission | `falsificado`, `repetido`, `cebo` |
| Unsigned order to loosen the tourniquet | HMAC with the medic key and a one-time nonce | Ignored, alarm raised | tests |
| Black box edited after the flight | SHA-256 chain | `registro -v` reports the first bad line | tests |

```mermaid
sequenceDiagram
    participant E as escena
    participant T as torniquete (old)
    participant G as manguito
    participant H as HAM
    participant T2 as torniquete (new)
    Note over T,G: MsgSend every 20 ms: MG_LEER then MG_ESCRIBIR
    E->>T: SIGKILL
    Note over G: 100 ms without MG_ESCRIBIR
    G->>G: pump off, valve closed, pressure held
    H->>T2: restart (same command line)
    T2->>T2: shm_open /medjay_torniquete: active, target 229 mmHg
    T2->>G: MG_LEER, MG_ESCRIBIR
    Note over G: "the controller is talking again"
```

## Security notes

- The alert is 20 bytes: soldier id and counter in clear, position, severity and reason encrypted with a keystream from HMAC-SHA256, and an HMAC signature over the first 16 bytes (encrypt then sign). See [`src/aviso.c`](../software/src/aviso.c).
- Keys in [`src/claves.c`](../software/src/claves.c) are **fixed demo keys** so that tests are reproducible. A real system would keep them in a secure element and rotate them.

### Security policy (secpol)

On the secure QNX image (`medjay-segura.ifs`) each process runs with its own type and may only connect to the processes it sends messages to in [`src/rutas.c`](../software/src/rutas.c). If someone takes over the AI process, it can still talk to `mision`, `registro`, `estacion` and `escena`, but not to `vuelo`, `/dev/pixhawk` or `torniquete`.

- **Type switch.** Every program calls `secpol_transition_type(NULL, "<name>", 0)` at start ([`qnx/comun.c`](../software/qnx/comun.c)). The `derive_type` rules give the same type whether `medjay` spawned the process or HAM restarted it. Without a policy the call does nothing.
- **Policy.** [`qnx/imagen/medjay.secpol`](../software/qnx/imagen/medjay.secpol): one type per process, `channel_connect` only to the types it sends to, `allow_attach` so that only `pixhawk_t` and `lidar_t` register their devices. It was learned with `secpolgenerate` over six missions and then reviewed by hand.
- **Images.** `make QNX=1 imagen-generar` builds the learning image and `make QNX=1 imagen-segura` the enforcing one. Both come from `medjay.build` with only the startup script replaced ([`arranque-generar.build`](../software/qnx/imagen/arranque-generar.build), [`arranque-segura.build`](../software/qnx/imagen/arranque-segura.build)). The enforcing script runs `secpolpush` first and starts the system services with `on -T <type>`.
- **Test.** [`qnx/intruso.c`](../software/qnx/intruso.c) switches to `ia_t` and tries 7 connections. On the secure image 5 are refused; on the normal image all 7 open. Logs and line references: [QNX-EVIDENCE.md](QNX-EVIDENCE.md#security-policies-secpol).

## Glossary

| Spanish | English |
|---|---|
| aviso | alert (the 20-byte message from the wrist monitor) |
| buscador | searcher (thermal camera and UWB beacon) |
| caja negra | black box |
| carga | load (CPU load generator) |
| caso | scenario |
| cofre | kit, the medical box lowered by the winch |
| enlace | link (radio) |
| escena | scene, the simulated outside world |
| estación (de tierra) | ground station |
| herido | casualty |
| hueco | gap, a clear spot for the cable |
| intruso | intruder, the secpol test tool |
| manguito | cuff (inflatable tourniquet hardware) |
| misión | mission |
| navegación | navigation |
| piezas | pieces, the portable modules |
| prueba, pruebas | test, tests |
| registro | log, black box process |
| rutas | routes, the routing table |
| torniquete | tourniquet controller |
| vuelo | flight |
| bien / mal | passed / failed |
