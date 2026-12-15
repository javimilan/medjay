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
  <a href="https://youtu.be/IIpTPFJjnkM">Video</a> ·
  <a href="README.es.md">Español</a>
</p>

<p align="center"><a href="https://youtu.be/IIpTPFJjnkM"><img src="docs/img/video.jpg" alt="Demo video: real QNX 8.0 takes in QEMU. The AI process is killed and HAM restarts it, the CPU is saturated and the tourniquet loop misses zero cycles, and a hijacked process is refused by the security policy" width="100%"></a></p>
<p align="center"><a href="https://youtu.be/IIpTPFJjnkM"><b>▶ Watch the 2-minute demo on YouTube</b></a> · <a href="docs/video/medjay-demo.mp4">MP4 in this repository</a></p>
<p align="center">English with subtitles</p>

Everything on screen in the video is a real take: QNX 8.0 in QEMU with hardware virtualisation, the ground station recorded live and the QNX console as it came out. Fast-forwarded takes are labelled. Raw console logs: [`docs/qemu/2026-12-15-*`](docs/qemu).

## Overview

MedJay 2.0 is an autonomous medical drone concept for front-line casualty care. A soldier's wrist monitor detects a life-threatening bleed and sends a short signed and encrypted alert. The command post has 30 seconds to veto; if nobody does, the drone takes off on its own, finds the casualty with GPS, a thermal camera and a UWB beacon, and lowers a 2.3 kg MARCH medical kit on a 20 m winch without landing. Before it lowers the kit, a LiDAR measures the real height and looks for a gap clear of branches and wires. Inside the kit, an inflatable tourniquet is held at 229 mmHg by a real-time control loop that only a medic's signature can loosen.

The airframe is a 3.2 m VTOL flying wing with four lift fans hidden inside the wing behind louvers that close in cruise. It cruises at 120 km/h and has a radius of about 54 km with a 20 % energy reserve.

The mission computer runs **QNX 8.0**. The flight software is written in C11 and split into 18 programs that talk only through QNX message passing. A QNX security policy gives each process its own type and lets it reach only the processes it talks to. The same C modules also build with plain GCC on a PC, where they run as one program and simulate all 27 mission scenarios.

| Key figure | Value | Source |
|---|---|---|
| Alert to kit on the ground, casualty at 20 km | 13.6 min | simulation (`hemorragia20`) |
| Radius with 20 % reserve | 54.4 km in still air, 49.5 km with 10 m/s wind | simulation (`sim_mision radio`) |
| Tourniquet to 229 mmHg | 7.6 s, then 99.7 % of the time within ±10 mmHg | simulation (`hemorragia20`) |
| QNX programs | 18 (17 per mission, supervisor included, plus the `carga` load generator) | [`software/qnx/`](software/qnx) |
| Automated tests | 65, all passing | [`software/test/pruebas.c`](software/test/pruebas.c) |
| Mission scenarios | 27 | [`software/src/casos.c`](software/src/casos.c) |

Airframe figures come from design calculations and the simulator. There is no thrust bench data or flight test yet.

<p align="center">
  <img src="docs/img/despegue.jpg" alt="The wing with the louvers of the four lift fans open for vertical take-off" width="32%">
  <img src="docs/img/cofre.jpg" alt="The drone hovering while the winch lowers the medical kit to the ground" width="32%">
  <img src="docs/img/kit.jpg" alt="The open MARCH kit with tourniquets, dressings, freeze-dried plasma and a blanket" width="32%">
</p>

<p align="center">
  <img src="docs/img/bosque.jpg" alt="The wing in woodland camouflage, cruising over a forest" width="32%">
  <img src="docs/img/atardecer.jpg" alt="The wing in night camouflage, cruising over a forest at dusk" width="32%">
  <img src="docs/img/estudio.jpg" alt="The wing on its skids in a dark studio, lit from behind in red" width="32%">
</p>

<p align="center"><img src="docs/img/vistas.jpg" alt="Top, front, side and three-quarter views at the same scale: 3,200 mm span, 540 mm tall on its skids, 1,450 mm long" width="100%"></p>

<p align="center"><a href="docs/video/rescate.mp4"><img src="docs/img/rescate.jpg" alt="An 8-second rendered scene: the drone hovers over a shelled forest in the fog and lowers the kit on its cable to a wounded soldier and a teammate" width="100%"></a></p>

<p align="center"><sub>Rendered in Blender from the same 3D model as the <a href="https://medjay-dron.pages.dev/diseno">design page</a>, with the two camouflage patterns of that page. The 8-second clip (click the picture) is a rendered scene, not flight footage: the drone has not been built yet.</sub></p>

## Try it in one command

You need GCC and GNU Make. On Windows use [WinLibs GCC](https://winlibs.com) (`winget install BrechtSanders.WinLibs.POSIX.UCRT`) and run from Git Bash, where Make is called `mingw32-make`.

```sh
git clone https://github.com/javimilan/medjay.git && cd medjay
make demo                # Linux and macOS
mingw32-make demo        # Windows (Git Bash)
```

`make demo` builds the software, runs the 65 tests, runs the 27 scenarios and then prints every event of one mission. Choose the mission with `make demo SCENARIO=matar-ia`. The programs print in Spanish, the team's working language. Trimmed output, with translations after `#`:

```text
65 bien, 0 mal                                                   # 65 passed, 0 failed

Caso           Resultado                   Cofre en      Batería Kit
                                              (min)  al aterrizar
hemorragia20   entregado                       13.6 1086 Wh (58%) M1 M2 M3 M4 C7 H8
...
hemorragia55   rechazada                          -             - -
...
arbol          entregado                       11.1 1195 Wh (63%) M1 M2 M3 M4 C7 H8
arbol-sin-lidar no entregado                       - 1206 Wh (64%) M1 M2 M3 M4 C7 H8
...
Radio máximo con reserva del 20 %: 54.4 km sin viento, 49.5 km con 10 m/s.

     425.8 s  [escena] Se mata el proceso «ia» en pleno vuelo        # the AI process is killed in cruise
     955.3 s  La IA propone M1 M2 M3 M4 C7 H8 (urgencia inmediata)    # it is back and proposes the kit
     955.3 s  Por qué: hemorragia; shock; pierna; FC 142, PAS 78, SpO2 94%   # and says why
    1014.2 s  Cofre en el suelo junto al herido; recoge el cable     # kit on the ground
Resultado: entregado                                                # result: delivered
```

Each scenario also writes a tamper-evident black box to `software/out/caja_negra_<scenario>.log`.

To run the same code as separate QNX processes inside QEMU, follow the [Codelab](docs/CODELAB.md).

## Build and run on QNX

| | |
|---|---|
| QNX version | QNX SDP 8.0, with the High Availability Manager package |
| Target | QEMU, x86_64 |
| Toolchain | `qcc -Vgcc_ntox86_64`, `mkifs`, GNU Make, QEMU, Python 3 |
| Tested on | Windows 11 with Git Bash and QEMU from MSYS2 |

```sh
source ~/qnx800/qnxsdp-env.sh        # where you installed the SDP
cd software
make QNX=1 imagen                    # 18 programs + boot image bin/qnx/x86_64/medjay.ifs
python qnx/imagen/qemu.py            # boots QNX in QEMU and opens its console
```

At the QNX prompt, `medjay -x 20 hemorragia20` runs a full mission at 20x speed. With the security policy enforced: `make QNX=1 imagen-segura`, then `python qnx/imagen/qemu.py -i bin/qnx/x86_64/medjay-segura.ifs`. Step by step, with what each command should print: [Codelab](docs/CODELAB.md), steps 4 to 11.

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
        lidar["lidar<br/>resource manager /dev/lidar"]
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
    buscador -- "height and gap, read/write" --> lidar
    mision -- winch --> cofre
    escena -- inflate --> torniquete
    torniquete -- "MsgSend every 20 ms" --> manguito
    radio -- "ground orders, medic signature" --> mision
    estacion -- "/dev/ser2 uplink" --> radio
    mision -- events --> registro
```

Processes, all 30 message types, the LiDAR, the security policy, timing and failure handling: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Why QNX

Every row links to the code that uses the feature. The full list, with how each one was tested, is in [docs/QNX-EVIDENCE.md](docs/QNX-EVIDENCE.md).

| QNX feature | Where | What it gives the drone |
|---|---|---|
| Native message passing (`MsgSend`, `MsgReceive`, `MsgReply`) | [`src/bus_qnx.c`](software/src/bus_qnx.c#L95-L123), [`src/bus_qnx.c`](software/src/bus_qnx.c#L190-L208) | 30 message types between isolated processes, synchronous and copy-based, no shared mutable state |
| Name service (`name_attach`, `name_open`) | [`src/bus_qnx.c`](software/src/bus_qnx.c#L141), [`qnx/manguito.c`](software/qnx/manguito.c#L76) | Processes find each other by name and reconnect after a restart |
| Resource manager | [`qnx/pixhawk.c`](software/qnx/pixhawk.c#L215-L226), [`qnx/lidar.c`](software/qnx/lidar.c#L64-L77) | The flight controller appears as `/dev/pixhawk` and speaks MAVLink v2, like a real serial port. The LiDAR appears as `/dev/lidar` |
| `SCHED_SPORADIC` | [`qnx/torniquete.c`](software/qnx/torniquete.c#L122-L140), [`qnx/vuelo.c`](software/qnx/vuelo.c#L180-L192) | The tourniquet loop has 5 ms of CPU guaranteed every 20 ms, and drops to priority 8 if it overruns |
| High Availability Manager | [`qnx/medjay.c`](software/qnx/medjay.c#L94-L110) | `torniquete`, `vuelo`, `radio`, `ia` and `navegacion` are restarted when they die |
| Shared memory (`shm_open`, `mmap`) | [`qnx/comun.c`](software/qnx/comun.c#L191-L199), [`qnx/torniquete.c`](software/qnx/torniquete.c#L154-L174) | A restarted tourniquet controller reads its last state and keeps squeezing |
| Kernel timeouts (`TimerTimeout`) | [`qnx/manguito.c`](software/qnx/manguito.c#L84-L85) | The cuff closes its valve if the controller is silent for 100 ms |
| Process spawning (`posix_spawn`) | [`qnx/medjay.c`](software/qnx/medjay.c#L51-L60) | One supervisor starts and stops all mission processes |
| Custom boot image (`mkifs`) | [`qnx/imagen/medjay.build`](software/qnx/imagen/medjay.build) | Kernel, drivers, HAM and the 18 programs in one image, no disk |
| Serial driver (`devc-ser8250`) | [`qnx/imagen/medjay.build`](software/qnx/imagen/medjay.build#L26), [`qnx/estacion.c`](software/qnx/estacion.c#L282-L285) | Ground station link over `/dev/ser2`, like a telemetry modem |
| `SCHED_FIFO` load | [`qnx/carga.c`](software/qnx/carga.c#L51) | Saturates the CPU to show that the real-time loop still runs |
| Security policies (`secpol`) | [`qnx/comun.c`](software/qnx/comun.c#L140), [`qnx/imagen/medjay.secpol`](software/qnx/imagen/medjay.secpol) | Each process has its own type and can only connect to the processes it sends to. A hijacked AI process cannot reach the flight controller or the tourniquet |

## Scenarios

All 27 run on the PC with `make sim` and on QNX with `medjay -x 20 <scenario>`. Results below are from the PC simulation. Each one is described in [docs/SCENARIOS.md](docs/SCENARIOS.md).

| Scenario | What happens | Result |
|---|---|---|
| `hemorragia20` | Thigh bleed at 20 km; the cuff leaks and slips after it is applied | Delivered at 13.6 min, lands with 58 % |
| `hemorragia40` | Thigh bleed at 40 km | Delivered at 23.6 min, 34 % |
| `hemorragia50` | Thigh bleed at 50 km | Delivered at 28.6 min, 23 % |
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
| `arbol` | Casualty under a tree | The LiDAR finds a clear gap 6 m away, delivered |
| `arbol-sin-lidar` | The same tree, LiDAR broken | The cable snags 3 times, the winch retracts: not delivered |
| `zanja` | Casualty in a 1.5 m ditch | The altimeter reads 21.5 m, not 20; delivered |
| `matar-ia` | `SIGKILL` to the AI process in cruise | Restarted, asks again, delivered |
| `matar-radio` | `SIGKILL` to the radio process | Restarted by HAM on QNX, delivered |
| `matar-vuelo` | `SIGKILL` to the flight process | The Pixhawk keeps flying, HAM restarts the process, delivered |

## Tests

```sh
make test               # or: mingw32-make test
```

[`software/test/pruebas.c`](software/test/pruebas.c) holds 65 checks in 17 groups: SHA-256 and HMAC against official vectors (FIPS 180, RFC 4231), the 20-byte alert (replay, forgery, bit flips, encryption), triage, energy, the tourniquet loop (including a 0.4 s controller crash), MAVLink v2 frames compared byte for byte with `pymavlink`, the simulated Pixhawk, GPS spoofing, radio jamming, the UWB beacon, the winch, the LiDAR and the black box. The [CI workflow](.github/workflows/ci.yml) builds and runs them on Ubuntu on every push.

The QNX build (`make QNX=1 imagen`) needs the QNX SDP and cannot run in public CI. It was built with `qcc` without warnings and run end to end in QEMU on 03-12-2026 and 07-12-2026, the second time also with the enforced security policy; see [docs/QNX-EVIDENCE.md](docs/QNX-EVIDENCE.md).

## Repository layout

```text
medjay/
├── software/               flight software, C11
│   ├── include/            message types (mensajes.h), module interfaces (piezas.h)
│   ├── src/                portable modules: mission, tourniquet, MAVLink, alert, black box...
│   │   ├── bus.c           in-memory bus for the PC simulation
│   │   └── bus_qnx.c       the same bus over MsgSend/MsgReceive on QNX
│   ├── qnx/                one main() per QNX process: supervisor, cuff, Pixhawk...
│   │   └── imagen/         mkifs buildfiles, security policy and QEMU launcher
│   ├── test/pruebas.c      the 65 tests
│   ├── ver/ver.html        plots of the first scenario (reads out/datos.js)
│   └── Makefile            PC build, tests, simulation and QNX targets
├── estacion/               ground station: Python bridge and web page
├── web/                    public website (static, Cloudflare Pages)
├── docs/                   architecture, QNX evidence, codelab, scenarios, QEMU logs, renders, demo video
├── tools/                  link checker and the team's sync script
├── .github/                CI, issue and pull request templates
└── Makefile                shortcuts: make demo, make test, make sim
```

Source identifiers and comments are in Spanish. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#glossary) has a glossary.

## What is simulated and what is real

| Part | Status |
|---|---|
| QNX processes, message passing, HAM, `SCHED_SPORADIC`, resource managers, security policy, boot image | **Real**: runs on QNX 8.0 in QEMU (x86_64) |
| Mission logic, alert crypto, MAVLink v2 encoder and decoder, black box | **Real code**, tested on the PC and run on QNX |
| Flight controller | Simulated Pixhawk (`pixhawk`) with an energy model of the wing; PX4 SITL is the next step |
| LiDAR | Simulated (`lidar`, resource manager on `/dev/lidar`): 1535 nm altimeter and a 905 nm scanner modelled on the LightWare SF45/B |
| Cuff, pump, valve and pressure sensor | Simulated (`manguito`); simplified physiology, pending medical review |
| Soldier, vital signs, GPS, camera, radio, enemy, weather | Simulated (`monitor`, `escena`, shared world in `/dev/shmem/medjay_mundo`) |
| Real-time latency figures | Measured in QEMU with hardware virtualisation (WHPX) on a desktop PC, not on the drone's computer. With both CPUs saturated for 20 s, the `SCHED_SPORADIC` tourniquet loop missed 0 of 8,260 cycles (7.3 ms worst wake-up delay); at normal priority it froze for 19.98 s. [Log](docs/qemu/2026-12-07-tiempo-real-whpx.txt) |
| Airframe | Design and renders only. No thrust bench, scale model or prototype |
| Keys | Fixed demo keys in [`src/claves.c`](software/src/claves.c), for reproducible tests only |

## Roadmap

Done for the hackathon: the 18 QNX programs, HAM restarts, sporadic scheduling, the Pixhawk and LiDAR resource managers, the boot image, the enforced security policy, 27 scenarios, 65 tests and a redesigned ground station page with a LiDAR panel for the last metres, a live real-time panel for the tourniquet loop and the HAM-guarded processes, and an automatic evacuation report (9-line MEDEVAC request and MIST handover).

Next, not promised:

- Repeat the loop latency measurement on real hardware, a Raspberry Pi 4 (`make QNX=1 ARCH=aarch64le procesos`), with and without `carga`.
- Replace the simulated Pixhawk with PX4 SITL; `vuelo` already speaks MAVLink and does not change.
- Medical review of the vital-sign and cuff models.
- Tactical map in the ground station.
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
