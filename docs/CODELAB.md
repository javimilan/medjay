# Codelab: a self-healing real-time system on QNX 8.0

**Kill a process in the middle of a drone mission and watch QNX bring it back.**

In this codelab you take a medical drone's mission software, run it on your PC, rebuild it as 18 QNX 8.0 programs, boot it in QEMU from your own boot image, and then kill processes in mid-flight. The High Availability Manager (HAM) restarts them, a hardware watchdog holds a tourniquet while its controller is dead, and the restarted controller picks up where it left off from shared memory. An optional last step locks every process down with a security policy.

| | |
|---|---|
| Time | about 60 minutes (15 without QNX) |
| Level | intermediate C, basic shell |
| You will use | message passing, `name_attach`, resource managers, `SCHED_SPORADIC`, HAM, shared memory, `TimerTimeout`, `mkifs`, QEMU and, optionally, `secpol` |
| Tested on | Windows 11 with Git Bash, QNX SDP 8.0, QEMU from MSYS2 (03-12-2026 and 07-12-2026). The PC part also runs in CI on Ubuntu |

## What you will learn

1. How to write code that runs both as one portable program and as isolated QNX processes.
2. How QNX native message passing replaces function calls between modules, without deadlocks.
3. How to expose a simulated device as a file with a resource manager.
4. How to give a control loop a guaranteed CPU budget with `SCHED_SPORADIC`.
5. How to make processes restart themselves with HAM, and how to keep state across the restart.
6. How to build a minimal QNX boot image with `mkifs` and run it in QEMU.
7. Optional: how to give each process its own security type, so it can only reach the channels it needs.

## Step 0. Prerequisites

For steps 1 to 3 (PC only):

- Git, GCC and GNU Make.
  - Linux: `sudo apt install build-essential git`
  - macOS: `xcode-select --install`
  - Windows: [Git for Windows](https://git-scm.com/download/win) and WinLibs GCC: `winget install BrechtSanders.WinLibs.POSIX.UCRT`. Run every command from **Git Bash**, and type `mingw32-make` wherever this guide says `make`.

For steps 4 to 11 (QNX):

- QNX SDP 8.0 with the **QNX SDP 8.0 High Availability Manager** package, installed from the QNX Software Center (it is a separate package; without it the link fails on `-lham`). QNX offers free non-commercial licences.
- QEMU for x86_64.
  - Linux: `sudo apt install qemu-system-x86`
  - Windows: MSYS2, then `pacman -S mingw-w64-ucrt-x86_64-qemu`. The launcher also looks in `C:/msys64/ucrt64/bin`.
- Python 3 to drive the QEMU console.

## Step 1. Get the code and run the tests

```sh
git clone https://github.com/javimilan/medjay.git
cd medjay/software
make prueba
```

`prueba` means "test". The output lists 65 checks in 17 groups and ends with:

```text
Caja negra
  bien  la cadena de hashes cuadra
  bien  si alguien cambia una línea, se nota

65 bien, 0 mal
```

`bien` is "pass", `mal` is "fail". The program exits with status 1 if any check fails, which is how CI catches regressions.

## Step 2. Fly the 27 missions on the PC

```sh
make sim
```

You get one line per scenario: result, minutes from the alert to the kit on the ground, battery left at landing and the kit chosen by the AI. Now look at one mission event by event:

```sh
./bin/sim_mision matar-ia
```

```text
     231.0 s  Nadie veta en 30 s: despega
     425.8 s  [escena] Se mata el proceso «ia» en pleno vuelo
     955.3 s  La IA propone M1 M2 M3 M4 C7 H8 (urgencia inmediata)
     955.3 s  Por qué: hemorragia; shock; pierna; FC 142, PAS 78, SpO2 94%
    1014.2 s  Cofre en el suelo junto al herido; recoge el cable
Resultado: entregado · ... · IA reiniciada
```

On the PC the "kill" is simulated: the AI module simply stops for a while. In step 7 it becomes a real `SIGKILL`.

Each mission also leaves a black box in `out/caja_negra_<scenario>.log`. Every line ends with a SHA-256 hash of the previous hash plus the line, so editing any line breaks the chain from that point on.

## Step 3. Read how a module becomes a process

Open [`include/bus.h`](../software/include/bus.h). Every module ("piece") only uses `bus_publicar()` to send and `bus_suscribir()` to receive. It never calls another piece. There are two implementations:

- [`src/bus.c`](../software/src/bus.c), about 30 lines: an in-memory queue for the PC.
- [`src/bus_qnx.c`](../software/src/bus_qnx.c): QNX message passing.

The QNX version is the heart of this codelab. Three parts matter.

**Register a name** ([line 141](../software/src/bus_qnx.c#L141)). Each process creates a channel that others can find as `/dev/name/local/medjay_<piece>`:

```c
adjunto = name_attach(NULL, nombre, 0);       /* nombre = "medjay_vuelo", for example */
```

**Receive in a thread that never sends** ([lines 95-123](../software/src/bus_qnx.c#L95-L123)). The thread blocks in `MsgReceive()`, copies the message into a local queue and replies immediately:

```c
rcvid_t rcvid = MsgReceive(adjunto->chid, &r, sizeof r, NULL);
...
if (encolar(&r.bus.m) == 0) MsgReply(rcvid, EOK, NULL, 0);
else MsgError(rcvid, EAGAIN);                 /* queue full: the sender is not held */
```

Why a separate thread? `MsgSend()` blocks the sender until the receiver replies. If process A sends to B while B is sending to A, and both used their main thread for both jobs, they would wait for each other forever. A receive thread that only receives and replies breaks that cycle.

**Send, and survive a restart** ([lines 190-208](../software/src/bus_qnx.c#L190-L208)). Publishing is one `MsgSend()` per subscriber from the routing table in [`src/rutas.c`](../software/src/rutas.c). If the receiver has died and been restarted, the old connection fails, so the code closes it, opens the name again and retries once:

```c
if (MsgSend(coid, &tr, sizeof tr, NULL, 0) != -1) r = 0;
else if (errno == EAGAIN) break;
else { name_close(coid); dest[p].coid = -1; dest[p].reintento = 0; }   /* restarted: reconnect */
```

Each file in [`qnx/`](../software/qnx) is then a short `main()` that opens the bus and runs one piece. Compare [`qnx/ia.c`](../software/qnx/ia.c) with [`src/ia.c`](../software/src/ia.c).

## Step 4. Build the 18 QNX programs and the boot image

Load the SDP environment and build:

```sh
source ~/qnx800/qnxsdp-env.sh     # adjust to where you installed the SDP (Linux or Git Bash)

cd medjay/software
make QNX=1 imagen
```

`imagen` means "image". This does three things:

1. Compiles every portable piece once to an object in `obj/qnx/x86_64/` with `qcc -Vgcc_ntox86_64`.
2. Links one program per file in `qnx/` into `bin/qnx/x86_64/`. Only `medjay` links `-lham`.
3. Runs `mkifs qnx/imagen/medjay.build bin/qnx/x86_64/medjay.ifs`.

Open [`qnx/imagen/medjay.build`](../software/qnx/imagen/medjay.build). It is the whole operating system: the startup program and the microkernel `procnto-smp-instr`, a startup script that starts the system logger, two serial ports with `devc-ser8250`, `pipe` and `ham`, a shell, a few utilities, our 18 programs and the `intruso` test tool. No disk is needed: everything lives in `/proc/boot`.

> **Windows tip.** With the SDP environment loaded, `head` and `tail` in Git Bash pipes may fail. Use `/usr/bin/tail` if you need them.
>
> **No HAM package?** Build with `make QNX=1 HAM=0 imagen`. The supervisor then restarts crashed processes itself, and you can still do every step except the HAM part of step 7.

## Step 5. Boot QNX in QEMU

```sh
python qnx/imagen/qemu.py          # from software/
```

The launcher starts QEMU with `-kernel bin/qnx/x86_64/medjay.ifs`, connects the first serial port to your terminal (through `127.0.0.1:5555`) and exposes `/dev/ser2` on `127.0.0.1:5556` for the ground station. You should see:

```text
MedJay 2.0 sobre QNX 8.0: arrancando
Listo. Prueba: medjay -h
#
```

Try a few commands at the `#` prompt:

```sh
medjay -h          # the 27 scenarios
pidin              # the processes running right now: procnto, slogger2, devc-ser8250, ham, ksh...
ls /proc/boot      # everything that is in the image
```

Press `Ctrl+]` to leave the console.

> Without hardware virtualisation QEMU emulates the CPU (TCG). Everything works, only slower, and timing numbers are not meaningful.

## Step 6. Run a mission as 17 processes

```sh
medjay -x 20 hemorragia40
```

`-x 20` runs the mission clock 20 times faster than real time. The tourniquet loop always runs in real time. Each line is prefixed with the process that wrote it and the mission time:

```text
[medjay     ...] HAM vigila torniquete, vuelo, radio, ia y navegacion: si caen, los levanta
[pixhawk    ...] Listo en /dev/pixhawk: Pixhawk simulada (PX4, VTOL), MAVLink v2, viento 0 m/s
[vuelo      ...] Conectado a /dev/pixhawk por MAVLink v2; lazo a 50 Hz con SCHED_SPORADIC (prioridad 45)
[torniquete ...] Lazo a 50 Hz con SCHED_SPORADIC: prioridad 50, 5 ms garantizados cada 20 ms
```

Three QNX features are already at work here:

- **Resource manager.** `pixhawk` registered `/dev/pixhawk` with `resmgr_attach()` ([`qnx/pixhawk.c:225`](../software/qnx/pixhawk.c#L225)). `vuelo` talks to it with plain `open()`, `write()` and `read()`, exactly as it would talk to the serial port of a real Pixhawk. Behind the scenes, each `read()` and `write()` is a QNX message to the `pixhawk` process.
- **Sporadic scheduling.** The tourniquet thread runs at priority 50 with a budget of 5 ms every 20 ms ([`qnx/torniquete.c:122-140`](../software/qnx/torniquete.c#L122-L140)). If it ever used more, it would drop to priority 8 until its budget is replenished, so a bug in the loop cannot starve the rest of the system.
- **Supervisor.** `medjay` started every process with `posix_spawn()` and registered the critical ones with HAM.

## Step 7. Kill the AI in mid-flight and watch HAM restart it

```sh
medjay -x 20 matar-ia
```

Two minutes into the cruise, the `escena` process looks up the pid of `ia` in the shared process table and sends it a real `SIGKILL` ([`qnx/escena.c:38`](../software/qnx/escena.c#L38)). Watch for:

```text
[escena     ...] SIGKILL al proceso «ia» (pid ...)
[ia         ...] Reiniciada por HAM (arranque 2): vuelve a pedir lo que le falte
...
=== Resumen: Se mata la IA en pleno vuelo: el supervisor la levanta ===
Reinicios de ia: 1 (HAM)
```

The flight never noticed: `vuelo` and `pixhawk` are separate processes with their own memory. When the drone arrives, the new `ia` asks the buddy again where the wound is, and the mission delivers.

How the supervisor set this up ([`qnx/medjay.c:94-110`](../software/qnx/medjay.c#L94-L110)):

```c
q->ham = ham_attach(nombre, ND_LOCAL_NODE, q->pid, q->linea, 0);
ham_condition_t *c = ham_condition(q->ham, CONDDEATH, "muerte", HREARMAFTERRESTART);
ham_action_t *a = ham_action_restart(c, "reinicio", q->linea, HREARMAFTERRESTART);
```

An *entity* for the process, a *condition* that fires when it dies, and an *action* that runs its command line again. `HREARMAFTERRESTART` keeps the condition armed, so the process is restarted every time, not only once.

Now try the other two:

```sh
medjay -x 20 matar-radio      # the radio link process
medjay -x 20 matar-vuelo      # the flight process: the Pixhawk keeps flying the last order
```

`vuelo` keeps the last order it sent in shared memory (`/medjay_vuelo`), so after the restart it knows what the Pixhawk is doing and simply resumes reading telemetry.

**Compare with no HAM.** Run `medjay -s -x 20 matar-ia`. The supervisor now notices the death with `waitpid()` and respawns the process itself, printing how many milliseconds it took. That works, but then the supervisor is a single point of failure. HAM is a separate system service, so the restart policy does not depend on the health of our own code.

## Step 8. Kill the tourniquet controller while it is squeezing

This is the scenario that matters most medically: the controller dies while the cuff is holding 229 mmHg on a bleeding thigh.

```sh
medjay -x 20 hemorragia20
```

After the buddy puts the cuff on, the scene injects three faults, in real time: a leak at 15 s, a 50 mmHg slip at 30 s, and a `SIGKILL` to `torniquete` at 45 s. Watch for:

```text
[manguito   ...] El control lleva 100 ms sin hablar: paro la bomba y cierro la válvula. La presión se mantiene
[torniquete ...] Reiniciado (arranque 2, pid ...); estaba apretando y sigue sin soltar
[manguito   ...] El control vuelve a hablar
```

Two mechanisms are at work:

1. **A watchdog built on a kernel timeout.** The cuff process waits for messages with a bounded `MsgReceive()`: `TimerTimeout(..., _NTO_TIMEOUT_RECEIVE, ...)` ([`qnx/manguito.c:84-85`](../software/qnx/manguito.c#L84-L85)). If 100 ms pass without a write from the controller, it switches the pump off and closes the valve. The valve is normally closed, so pressure is held and only falls by the leak.
2. **State in shared memory.** The controller writes "active, target 229 mmHg, start time" to `/dev/shmem/medjay_torniquete` on every cycle. The new instance started by HAM finds the magic number there and continues squeezing at the same target ([`qnx/torniquete.c:154-174`](../software/qnx/torniquete.c#L154-L174)).

The summary prints how long the pressure stayed below arterial occlusion. On the PC (`./bin/sim_mision hemorragia20`) the same incident costs 1.4 s, limited by how fast the pump can inflate, not by the control software.

## Step 9. Check the black box

```sh
registro -v
```

```text
/dev/shmem/medjay_caja_negra.log: ... líneas, la cadena de hashes cuadra
```

Now tamper with it and check again:

```sh
echo "nothing happened here" >> /dev/shmem/medjay_caja_negra.log
registro -v
```

`registro` now reports the first line that does not match ("¡la línea N no cuadra!") and exits with status 1.

## Step 10. Optional: the ground station and the load test

**Ground station.** On the PC, in a second terminal at the repository root:

```sh
python estacion/servidor.py
```

Then in `software/`:

```sh
python qnx/imagen/qemu.py -c "medjay -x 20 -m veto"
```

Open http://127.0.0.1:8080. With `-m` (manual) the veto, the kit confirmation and the monitor revocation are yours to give. The veto button travels as JSON over QNX's second serial port `/dev/ser2` to the `estacion` process, through the drone's `radio` process (so a jammed link would queue it) and finally to `mision`.

**Both demos from the browser.** Start the mission with `-p` (test mode) and the ground station shows a «Matar» (kill) button for each HAM-guarded process and a «Saturar la CPU 20 s» button:

```sh
python qnx/imagen/qemu.py -c "medjay -x 20 -p hemorragia20"
```

The `estacion` process inside QNX does the work: a real `SIGKILL`, which HAM has to answer, and `carga` started with `posix_spawn`. These are not command-post orders and do not go through the drone's radio; without `-p` they are ignored. The «Tiempo real del torniquete» panel plots the tourniquet loop's worst and mean wake-up delay every half second. While `carga` runs, every normal-priority process stops, including the serial link to the browser, so the page reports a blackout and, when data comes back, what the loop did meanwhile: with `SCHED_SPORADIC`, about 1,000 cycles, none lost; with `medjay -n -p`, frozen for the whole 20 s.

**Load test.** `carga` starts one `SCHED_FIFO` thread per CPU at priority 20, above every normal process (10) and below the tourniquet loop (50):

```sh
(sleep 60; carga -s 20) &
medjay -x 20 hemorragia20           # loops with SCHED_SPORADIC
(sleep 60; carga -s 20) &
medjay -n -x 20 hemorragia20        # the same loops without real-time scheduling
```

At ×20 the cuff goes on about 55 s into the run, so `carga` saturates the CPU for 20 s while the tourniquet is working. Note that `manguito` runs at normal priority, yet the 50 Hz exchange keeps going: a QNX server thread receives at the priority of the client that sent the message (priority inheritance through message passing).

Compare the tourniquet's wake-up delay reports ("despierta con ... µs de retraso"). **This comparison is only meaningful with hardware virtualisation (KVM or WHPX) or on real hardware**; under TCG emulation the delays measure QEMU, not QNX. If your PC has virtualisation enabled, run `qnx/imagen/medir.sh kvm` on Linux, or `make QNX=1 imagen-whpx` and then `qnx/imagen/medir.sh whpx` on Windows. On our desktop with WHPX, the real-time loop missed 0 of 8,260 cycles under load and the normal-priority loop froze for 19.98 s.

**Raspberry Pi 4.** `make QNX=1 ARCH=aarch64le procesos` builds the same programs for 64-bit ARM.

## Step 11. Optional: lock it down with a security policy

So far any process can open a connection to any other. If someone took over the AI process, it could send orders to the flight process or the tourniquet. A QNX security policy (`secpol`) gives each process a type and lets each type connect only to what it needs.

Build the image with the policy and boot it:

```sh
make QNX=1 imagen-segura                                       # from software/
python qnx/imagen/qemu.py -i bin/qnx/x86_64/medjay-segura.ifs
```

```text
MedJay 2.0 sobre QNX 8.0: arrancando (secpol: política obligatoria)
Listo. Prueba: medjay -h. Tipos: pidin -f an_
#
```

Start a mission in the background, list the types and run the intruder:

```sh
medjay -x 20 matar-ia > /dev/shmem/m.log 2>&1 &
sleep 25                     # by now the AI has been killed and restarted
pidin -f an_                 # every process with its own type: torniquete_t, vuelo_t, ia_t...
intruso
```

`intruso` is a test tool, not part of the mission. It switches to the AI's type `ia_t` and tries to open seven connections:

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

The AI reaches the mission and the black box, which it really uses. The kernel refuses the rest. In the `pidin` list, the `ia` restarted by HAM already has `ia_t` again. Run `wait`, then `tail -n 12 /dev/shmem/m.log`: the mission ends as before, with "Reinicios de ia: 1 (HAM)".

Three pieces make this work:

1. **Each program picks its type.** At start every program calls `secpol_transition_type(NULL, "<name>", 0)` ([`qnx/comun.c:140`](../software/qnx/comun.c#L140)). Without a policy the call does nothing, so the normal image is unchanged.
2. **The policy.** [`qnx/imagen/medjay.secpol`](../software/qnx/imagen/medjay.secpol) has one type per process. `derive_type` rules give `torniquete` the type `torniquete_t` whether `medjay` spawned it or HAM restarted it. `channel_connect` lists the types each one may reach, taken from the routing table in `src/rutas.c`.
3. **The image.** `make QNX=1 imagen-segura` compiles the policy on the PC with `secpolcompile` and swaps the startup script for [`arranque-segura.build`](../software/qnx/imagen/arranque-segura.build). Its first command is `secpolpush`; the system services then start with `on -T <type>`. The policy cannot change until the next boot.

The policy was not written from scratch. `make QNX=1 imagen-generar` builds an image with `secpolgenerate`, which forbids nothing and records what each type does. We flew six missions on it, read `cat /dev/secpolgenerate/policy` and reviewed the result by hand.

**Compare with no policy.** Boot the normal image (`python qnx/imagen/qemu.py`) and run the same commands. `intruso` now opens every connection and reports `MAL` on five lines. The logs of both runs are in [`docs/qemu/`](qemu).

## What you built

- 18 programs on QNX 8.0 that share no mutable memory and talk only through messages.
- Two device driver-style resource managers: a simulated flight controller that looks like a serial port, and a LiDAR.
- Two control loops with a guaranteed CPU budget.
- Automatic restart of critical processes with HAM, and state that survives the restart.
- A hardware-style watchdog that fails safe.
- A bootable QNX image of your own, built with `mkifs`.
- Optionally, a security policy that keeps each process to the channels it needs.

## Troubleshooting

| Problem | Fix |
|---|---|
| `make: mingw32-make: command not found` on Windows | Add WinLibs to the path in Git Bash: `export PATH="$(ls -d ~/AppData/Local/Microsoft/WinGet/Packages/BrechtSanders.WinLibs.POSIX.UCRT*/mingw64/bin \| head -1):$PATH"` |
| Two "Caja negra" tests fail | You are on an old Makefile that did not create `out/`. Run `mkdir -p out` or update |
| `cannot find -lham` | Install the HAM package in the QNX Software Center, or build with `HAM=0` |
| `qcc: command not found` | Load the SDP environment first: `source <sdp>/qnxsdp-env.sh` |
| QEMU not found | Put `qemu-system-x86_64` in the `PATH`. On Windows install it with MSYS2 |
| `HAM no responde` | HAM is not running in the target. The boot image starts it; if you use another image, run `ham &` first |
| Timing numbers look bad | Check whether QEMU uses KVM or WHPX. With TCG emulation they are not meaningful |

Next: [ARCHITECTURE.md](ARCHITECTURE.md) explains every message and failure path, and [QNX-EVIDENCE.md](QNX-EVIDENCE.md) lists every QNX call with its line number.
