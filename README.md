<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="web/assets/logos/medjay-logo.svg">
    <source media="(prefers-color-scheme: light)" srcset="web/assets/logos/medjay-logo-negro.svg">
    <img src="web/assets/logos/medjay-logo.svg" alt="MedJay" width="420">
  </picture>
</p>

<p align="center"><b>No casualty waits alone.</b></p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue.svg" alt="License: Apache-2.0"></a>
  <img src="https://img.shields.io/badge/QNX-8.0-0b0c0b" alt="QNX 8.0">
  <img src="https://img.shields.io/badge/C-11-00599C?logo=c&logoColor=white" alt="C11">
  <a href="https://github.com/javimilan/medjay/actions/workflows/ci.yml"><img src="https://github.com/javimilan/medjay/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <img src="https://img.shields.io/badge/QNX%20Global%20Hackathon%202026-Robotics%20%26%20Medical-e5261c" alt="QNX Global Hackathon 2026, Robotics and Medical">
  <a href="README.es.md"><img src="https://img.shields.io/badge/lang-es-lightgrey.svg" alt="Leer en español"></a>
</p>

<p align="center">
  <a href="https://medjay-dron.pages.dev">Website</a> ·
  <a href="docs/ARCHITECTURE.md">Docs</a> ·
  <a href="docs/CODELAB.md">Codelab</a> ·
  Video (coming soon) ·
  <a href="README.es.md">Español</a>
</p>

<p align="center"><img src="docs/img/frente.jpg" alt="MedJay 2.0 flying wing seen from the front, hovering at night over a red-lit landing area" width="100%"></p>

## Overview

MedJay 2.0 is an autonomous medical drone concept for front-line casualty care. A soldier's wrist monitor detects a life-threatening bleed and sends a short signed and encrypted alert. The command post has 30 seconds to veto; if nobody does, the drone takes off on its own, finds the casualty with GPS, a thermal camera and a UWB beacon, and lowers a 2.3 kg MARCH medical kit on a 20 m winch without landing. Inside the kit, an inflatable tourniquet is held at 229 mmHg by a real-time control loop that only a medic's signature can loosen.

The airframe is a 3.2 m VTOL flying wing with four lift fans hidden inside the wing behind louvers that close in cruise. It cruises at 120 km/h and has a radius of about 54 km with a 20 % energy reserve.

The mission computer runs **QNX 8.0**. The flight software is written in C11 and split into 17 programs that talk only through QNX message passing. The same C modules also build with plain GCC on a PC, where they run as one program and simulate all 24 mission scenarios.

| Key figure | Value | Source |
|---|---|---|
| Alert to kit on the ground, casualty at 20 km | 13.5 min | simulation (`hemorragia20`) |
| Radius with 20 % reserve | 54.4 km in still air, 49.5 km with 10 m/s wind | simulation (`sim_mision radio`) |
| Tourniquet to 229 mmHg | 7.6 s, then 99.7 % of the time within ±10 mmHg | simulation (`hemorragia20`) |
| QNX programs | 17 (16 per mission plus the `carga` load generator) | [`software/qnx/`](software/qnx) |
| Automated tests | 58, all passing | [`software/test/pruebas.c`](software/test/pruebas.c) |
| Mission scenarios | 24 | [`software/src/casos.c`](software/src/casos.c) |

Airframe figures come from design calculations and the simulator. There is no thrust bench data or flight test yet.

<p align="center">
  <img src="docs/img/despegue.jpg" alt="The wing with the louvers of the four lift fans open for vertical take-off" width="32%">
  <img src="docs/img/cofre.jpg" alt="The drone hovering while the winch lowers the medical kit to the ground" width="32%">
  <img src="docs/img/kit.jpg" alt="The open MARCH kit with tourniquets, dressings, freeze-dried plasma and a blanket" width="32%">
</p>

## Try it in one command

You need GCC and GNU Make. On Windows use [WinLibs GCC](https://winlibs.com) (`winget install BrechtSanders.WinLibs.POSIX.UCRT`) and run from Git Bash, where Make is called `mingw32-make`.

```sh
git clone https://github.com/javimilan/medjay.git && cd medjay
make demo                # Linux and macOS
mingw32-make demo        # Windows (Git Bash)
```

`make demo` builds the software, runs the 58 tests, runs the 24 scenarios and then prints every event of one mission. Choose the mission with `make demo SCENARIO=matar-ia`. The programs print in Spanish, the team's working language. Trimmed output, with translations after `#`:

```text
58 bien, 0 mal                                                   # 58 passed, 0 failed

Caso           Resultado    Cofre en (min)  Batería al aterrizar  Kit
hemorragia20   entregado              13.5  1094 Wh (58%)         M1 M2 M3 M4 C7 H8
hemorragia55   rechazada                 -  -                     -
suplantacion   entregado              16.0   985 Wh (52%)         M1 M2 M3 M4 C7 H8
...
Radio máximo con reserva del 20 %: 54.4 km sin viento, 49.5 km con 10 m/s.

     425.8 s  [escena] Se mata el proceso «ia» en pleno vuelo     # the AI process is killed in cruise
     955.3 s  La IA propone M1 M2 M3 M4 C7 H8 (urgencia inmediata) # it is back and proposes the kit
    1008.2 s  Cofre en el suelo junto al herido; recoge el cable  # kit on the ground
Resultado: entregado                                             # result: delivered
```

Each scenario also writes a tamper-evident black box to `software/out/caja_negra_<scenario>.log`.

To run the same code as separate QNX processes inside QEMU, follow the [Codelab](docs/CODELAB.md).

## How it works

On QNX every module runs in its own process, registered as `medjay_<name>` with `name_attach()`. Publishing a message means one `MsgSend()` to each subscriber listed in the routing table ([`src/rutas.c`](software/src/rutas.c)). A dedicated receive thread in every process only calls `MsgReceive()` and replies at once, so two processes that message each other can never deadlock. The supervisor `medjay` spawns everything and asks the QNX High Availability Manager (HAM) to restart the critical processes when they die.

```mermaid
flowchart LR
    subgraph SUP[Supervisor]
        medjay["medjay<br/>posix_spawn, HAM"]
    end
    subgraph CRIT[Critical, restarted by HAM]
        torniquete["torniquete<br/>SCHED_SPORADIC prio 50<br/>5 ms every 20 ms"]
        vuelo["vuelo<br/>SCHED_SPORADIC prio 45"]
        radio[radio]
        ia[ia]
        navegacion[navegacion]
    end
    subgraph MIS[Mission]
        mision[mision]
        aviso[aviso]
        buscador[buscador]
        cofre[cofre]
        registro["registro<br/>SHA-256 black box"]
        estacion[estacion]
    end
    subgraph HW[Simulated hardware]
        pixhawk["pixhawk<br/>resource manager /dev/pixhawk"]
        manguito["manguito<br/>cuff, 100 ms watchdog"]
    end
    subgraph WORLD[Simulated world]
        monitor["monitor<br/>soldier's wrist unit"]
        escena["escena<br/>command, medic, enemy"]
    end

    medjay -. spawns and supervises .-> CRIT
    monitor -- "20-byte alert" --> aviso
    aviso -- valid alert --> mision
    mision -- flight orders --> vuelo
    vuelo -- "MAVLink v2 over read/write" --> pixhawk
    vuelo -- telemetry --> mision
    vuelo -- GPS and camera --> navegacion
    navegacion -- position source --> mision
    ia -- kit proposal --> mision
    mision -- search --> buscador
    buscador -- "UWB challenge" --> monitor
    mision -- winch --> cofre
    escena -- inflate --> torniquete
    torniquete -- "MsgSend every 20 ms" --> manguito
    radio -- "ground orders, medic signature" --> mision
    estacion -- "/dev/ser2 uplink" --> radio
    mision -- events --> registro
```

Processes, all 28 message types, timing and failure handling: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Why QNX

Every row links to the code that uses the feature. The full list, with how each one was tested, is in [docs/QNX-EVIDENCE.md](docs/QNX-EVIDENCE.md).

| QNX feature | Where | What it gives the drone |
|---|---|---|
| Native message passing (`MsgSend`, `MsgReceive`, `MsgReply`) | [`src/bus_qnx.c`](software/src/bus_qnx.c#L95-L123), [`src/bus_qnx.c`](software/src/bus_qnx.c#L190-L208) | 28 message types between isolated processes, synchronous and copy-based, no shared mutable state |
| Name service (`name_attach`, `name_open`) | [`src/bus_qnx.c`](software/src/bus_qnx.c#L141), [`qnx/manguito.c`](software/qnx/manguito.c#L76) | Processes find each other by name and reconnect after a restart |
| Resource manager | [`qnx/pixhawk.c`](software/qnx/pixhawk.c#L215-L226) | The flight controller appears as `/dev/pixhawk` and speaks MAVLink v2, like a real serial port |
| `SCHED_SPORADIC` | [`qnx/torniquete.c`](software/qnx/torniquete.c#L119-L137), [`qnx/vuelo.c`](software/qnx/vuelo.c#L180-L192) | The tourniquet loop has 5 ms of CPU guaranteed every 20 ms, and drops to priority 8 if it overruns |
| High Availability Manager | [`qnx/medjay.c`](software/qnx/medjay.c#L92-L108) | `torniquete`, `vuelo`, `radio`, `ia` and `navegacion` are restarted when they die |
| Shared memory (`shm_open`, `mmap`) | [`qnx/comun.c`](software/qnx/comun.c#L182-L190), [`qnx/torniquete.c`](software/qnx/torniquete.c#L151-L171) | A restarted tourniquet controller reads its last state and keeps squeezing |
| Kernel timeouts (`TimerTimeout`) | [`qnx/manguito.c`](software/qnx/manguito.c#L84-L85) | The cuff closes its valve if the controller is silent for 100 ms |
| Process spawning (`posix_spawn`) | [`qnx/medjay.c`](software/qnx/medjay.c#L49-L58) | One supervisor starts and stops all mission processes |
| Custom boot image (`mkifs`) | [`qnx/imagen/medjay.build`](software/qnx/imagen/medjay.build) | Kernel, drivers, HAM and the 17 programs in one image, no disk |
| Serial driver (`devc-ser8250`) | [`qnx/imagen/medjay.build`](software/qnx/imagen/medjay.build#L26), [`qnx/estacion.c`](software/qnx/estacion.c#L178-L181) | Ground station link over `/dev/ser2`, like a telemetry modem |
| `SCHED_FIFO` load | [`qnx/carga.c`](software/qnx/carga.c#L51) | Saturates the CPU to show that the real-time loop still runs |

## Scenarios

All 24 run on the PC with `make sim` and on QNX with `medjay -x 20 <scenario>`. Results below are from the PC simulation. Each one is described in [docs/SCENARIOS.md](docs/SCENARIOS.md).

| Scenario | What happens | Result |
|---|---|---|
| `hemorragia20` | Thigh bleed at 20 km; the cuff leaks and slips after it is applied | Delivered at 13.5 min, lands with 58 % |
| `hemorragia40` | Thigh bleed at 40 km | Delivered at 23.5 min, 35 % |
| `hemorragia50` | Thigh bleed at 50 km | Delivered at 28.5 min, 23 % |
| `hemorragia55` | Bleed at 55 km, beyond the battery | Rejected before take-off |
| `viento` | Bleed at 40 km with 10 m/s wind | Delivered at 32.1 min, 30 % |
| `neumotorax` | Tension pneumothorax at 15 km | Delivered, kit A5 R6 H8 |
| `shock` | Groin wound and shock at 30 km | Delivered, kit M3 M4 R6 C7 H8 (no tourniquet) |
| `torso` | Torso bleed at 20 km | Delivered, kit M4 C7 H8 (no tourniquet) |
| `falsa-alarma` | High heart rate from exercise | No alert sent |
| `cancelado` | Soldier cancels during the 15 s vibration | No alert sent |
| `falsificado` | Alert signed with a foreign key | Rejected |
| `repetido` | Enemy replays a recorded alert | Replay rejected, real alert delivered |
| `veto` | Command post vetoes the take-off | Vetoed |
| `cebo` | Captured monitor used as bait, revoked in flight | Aborts and returns |
| `suplantacion` | GPS spoofing in cruise | Detected, switches to visual navigation, delivered |
| `noche-sin-gps` | Night and GPS jammed, no camera fix | Dead reckoning, aborts when too uncertain |
| `inhibicion` | Radio jammed after the alert | Orders queue, acts without the medic after 90 s |
| `humanitario` | Thermal contact, beacon does not answer | Humanitarian mode, no kit dropped |
| `dos-personas` | Another person next to the casualty | The beacon identifies the right one |
| `enganche` | Winch cable snags | Retries, delivered |
| `sin-medico` | Nobody confirms the kit | Acts on its own after 90 s |
| `matar-ia` | `SIGKILL` to the AI process in cruise | Restarted, asks again, delivered |
| `matar-radio` | `SIGKILL` to the radio process | Restarted by HAM on QNX, delivered |
| `matar-vuelo` | `SIGKILL` to the flight process | The Pixhawk keeps flying, HAM restarts the process, delivered |

## Tests

```sh
make test               # or: mingw32-make test
```

[`software/test/pruebas.c`](software/test/pruebas.c) holds 58 checks in 16 groups: SHA-256 and HMAC against official vectors (FIPS 180, RFC 4231), the 20-byte alert (replay, forgery, bit flips, encryption), triage, energy, the tourniquet loop (including a 0.4 s controller crash), MAVLink v2 frames compared byte for byte with `pymavlink`, the simulated Pixhawk, GPS spoofing, radio jamming, the UWB beacon, the winch and the black box. The [CI workflow](.github/workflows/ci.yml) builds and runs them on Ubuntu on every push.

The QNX build (`make QNX=1 imagen`) needs the QNX SDP and cannot run in public CI. It was built with `qcc` without warnings and run end to end in QEMU on 03-12-2026; see [docs/QNX-EVIDENCE.md](docs/QNX-EVIDENCE.md).

## Repository layout

```text
medjay/
├── software/               flight software, C11
│   ├── include/            message types (mensajes.h), module interfaces (piezas.h)
│   ├── src/                portable modules: mission, tourniquet, MAVLink, alert, black box...
│   │   ├── bus.c           in-memory bus for the PC simulation
│   │   └── bus_qnx.c       the same bus over MsgSend/MsgReceive on QNX
│   ├── qnx/                one main() per QNX process: supervisor, cuff, Pixhawk...
│   │   └── imagen/         mkifs buildfile and QEMU launcher
│   ├── test/pruebas.c      the 58 tests
│   ├── ver/ver.html        plots of the first scenario (reads out/datos.js)
│   └── Makefile            PC build, tests, simulation and QNX targets
├── estacion/               ground station: Python bridge and web page
├── web/                    public website (static, Cloudflare Pages)
├── docs/                   architecture, QNX evidence, codelab, scenarios, renders
├── tools/                  link checker and the team's sync script
├── .github/                CI, issue and pull request templates
└── Makefile                shortcuts: make demo, make test, make sim
```

Source identifiers and comments are in Spanish. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#glossary) has a glossary.

## What is simulated and what is real

| Part | Status |
|---|---|
| QNX processes, message passing, HAM, `SCHED_SPORADIC`, resource manager, boot image | **Real**: runs on QNX 8.0 in QEMU (x86_64) |
| Mission logic, alert crypto, MAVLink v2 encoder and decoder, black box | **Real code**, tested on the PC and run on QNX |
| Flight controller | Simulated Pixhawk (`pixhawk`) with an energy model of the wing; PX4 SITL is the next step |
| Cuff, pump, valve and pressure sensor | Simulated (`manguito`); simplified physiology, pending medical review |
| Soldier, vital signs, GPS, camera, radio, enemy, weather | Simulated (`monitor`, `escena`, shared world in `/dev/shmem/medjay_mundo`) |
| Real-time latency figures | Not valid yet: QEMU ran without hardware virtualisation (TCG), so the measured 8 ms mean wake-up delay is emulation overhead |
| Airframe | Design and renders only. No thrust bench, scale model or prototype |
| Keys | Fixed demo keys in [`src/claves.c`](software/src/claves.c), for reproducible tests only |

## Roadmap

Done for the hackathon: the 17 QNX programs, HAM restarts, sporadic scheduling, the Pixhawk resource manager, the boot image, 24 scenarios, 58 tests and a working ground station page.

Next, not promised:

- Measure loop latency with KVM or on a Raspberry Pi 4 (`make QNX=1 ARCH=aarch64le procesos`), with and without `carga`.
- QNX security policies (`secpol`) so that each process can only reach the channels it needs.
- Replace the simulated Pixhawk with PX4 SITL; `vuelo` already speaks MAVLink and does not change.
- Medical review of the vital-sign and cuff models.
- Ground station design, tactical map and MEDEVAC report.
- Thrust bench, 1:2 scale model and prototype of the airframe.

## Team

| | |
|---|---|
| Javier Milán | Mechanical engineering: airframe design, mission logic, tourniquet control |
| Alejandro Palanca | Telecommunications: QNX processes, radio link, encrypted alert |
| Marc Rausell | Biotechnology: vital signs, triage, kit contents |
| Arnau Miquel | Multimedia: brand, ground station, video |

## Website

`web/` is a static site with no build step, published at [medjay-dron.pages.dev](https://medjay-dron.pages.dev) on Cloudflare Pages. Run `npm install`, then `npm run dev` to preview it locally and `npm run deploy` to publish (needs `npx wrangler login`).

## Safety and ethical use

MedJay is a hackathon concept. It is **not a certified medical device** and has never flown. Its purpose is humanitarian and defensive: first aid for the wounded, including a humanitarian mode for casualties who are not our own. It carries no weapon and does not use the red cross emblem. Read [ETHICAL-USE.md](ETHICAL-USE.md) before reusing this work, and [SECURITY.md](SECURITY.md) to report a vulnerability.

## License

[Apache License 2.0](LICENSE). No QNX proprietary files are redistributed: this repository holds source code, the `mkifs` buildfile and scripts only. Building for QNX requires your own QNX SDP 8.0 installation. To cite this work, use [CITATION.cff](CITATION.cff).
