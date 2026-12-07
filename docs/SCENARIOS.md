# Mission scenarios

MedJay ships 27 scenarios, defined in one table in [`software/src/casos.c`](../software/src/casos.c). The same table drives the PC simulator and the QNX supervisor, so every scenario runs in both.

```sh
# PC (from software/)
make sim                          # all 27, one summary line each
./bin/sim_mision <scenario>       # every event of one scenario
./bin/sim_mision radio            # maximum radius with and without wind

# QNX (inside QEMU, see CODELAB.md)
medjay -h                         # list
medjay -x 20 <scenario>           # mission clock ×20, tourniquet in real time
medjay -x 20 -m <scenario>        # manual: veto, kit confirmation and revocation from the ground station
```

Each run writes a black box: `software/out/caja_negra_<scenario>.log` on the PC, `/dev/shmem/medjay_caja_negra.log` on QNX.

The base is at 48.5000 N, 35.0000 E. Unless stated otherwise the casualty is soldier 17, the wound is on the thigh and there is no wind. Results are from the PC simulation (`make sim`, 07-12-2026); kit codes follow the MARCH order in the [kit table](#kit-codes).

## Bleeding and range

These check the energy model of the wing and the full delivery chain.

| Scenario | Setup | Result | What it shows |
|---|---|---|---|
| `hemorragia20` | Thigh bleed at 20 km. After the cuff is on, it leaks, then slips 50 mmHg, then (on QNX) the controller is killed | Delivered 13.6 min after the alert, lands with 1086 Wh (58 %). Tourniquet reaches 229 mmHg in 7.6 s, 99.7 % of the time within ±10 mmHg, minimum 179 mmHg, 1.4 s below arterial occlusion | Reference mission. Default scenario of `medjay`. On QNX it also shows the cuff watchdog and HAM restarting `torniquete` |
| `hemorragia40` | Thigh bleed at 40 km | Delivered at 23.6 min, 649 Wh (34 %) | Mid-range mission |
| `hemorragia50` | Thigh bleed at 50 km | Delivered at 28.6 min, 430 Wh (23 %) | Close to the limit |
| `hemorragia55` | Bleed at 55 km | Rejected before take-off | The mission checks energy for the round trip plus a 20 % reserve. Maximum radius is 54.4 km |
| `viento` | Bleed at 40 km with 10 m/s wind | Delivered at 32.1 min, 562 Wh (30 %) | Wind reduces the radius to 49.5 km |

## Triage

The AI proposes the kit from vital signs and from the buddy's answer to "where is the wound?". Where a tourniquet cannot help, it is not sent.

| Scenario | Setup | Result | What it shows |
|---|---|---|---|
| `neumotorax` | Tension pneumothorax at 15 km | Delivered at 11.1 min, kit A5 R6 H8 | Airway and chest seals, no haemorrhage items |
| `shock` | Groin wound and shock at 30 km | Delivered at 18.6 min, kit M3 M4 R6 C7 H8 | Junctional wound: haemostatic gauze and plasma, no tourniquet |
| `torso` | Torso bleed at 20 km | Delivered at 13.6 min, kit M4 C7 H8 | Nothing to compress: dressings and plasma |

## Alert security

The alert is 20 bytes over LoRa (56.6 ms on air at SF7, 125 kHz), encrypted and signed with HMAC-SHA256 (see [`src/aviso.c`](../software/src/aviso.c)).

| Scenario | Setup | Result | What it shows |
|---|---|---|---|
| `falsa-alarma` | High heart rate from exercise, normal blood pressure | No alert | The monitor combines signals; one bad reading is not enough |
| `cancelado` | The soldier cancels during the 15 s vibration | No alert | False alarms can be stopped by the wearer |
| `falsificado` | Alert signed with a key that is not ours | Rejected | Signature check |
| `repetido` | The enemy records the alert and replays it | Replay rejected; the real alert is served, delivered at 8.5 min | Counter-based replay protection |
| `cebo` | The monitor was captured and is used as bait; the command post revokes it while the drone is in the air | Aborts and returns with 1607 Wh (85 %) | Revocation list checked during the flight |

## Human control

| Scenario | Setup | Result | What it shows |
|---|---|---|---|
| `veto` | The command post vetoes during the 30 s countdown | Vetoed, no take-off | People can always stop the launch |
| `sin-medico` | Nobody confirms the kit | Acts on its own after 90 s, delivered at 12.4 min | The drone does not wait forever for a human who may be busy or jammed |

## Navigation and electronic warfare

| Scenario | Setup | Result | What it shows |
|---|---|---|---|
| `suplantacion` | GPS spoofing during cruise, casualty at 25 km | Spoofing detected, switches to visual navigation, delivered at 16.1 min | GPS and visual odometry are cross-checked; they must agree within 100 m |
| `noche-sin-gps` | Night and GPS jammed: no GPS and no camera fix | Dead reckoning; aborts when uncertainty passes 300 m, lands with 1328 Wh (70 %) | Knows when it no longer knows where it is |
| `inhibicion` | Radio jammed from shortly after the alert | Orders wait in the queue; nobody confirms, acts after 90 s, delivered at 14.9 min | Loss of link does not stop the mission |

## Finding the casualty and delivering

The last three use the LiDAR: a 1535 nm altimeter on below 45 m, and a 905 nm scanner that sweeps for 2 s before the kit is lowered and looks for a clear gap with 1.5 m free, at most 8 m away. See [ARCHITECTURE.md](ARCHITECTURE.md#lidar-in-the-last-metres).

| Scenario | Setup | Result | What it shows |
|---|---|---|---|
| `humanitario` | Thermal contact, but the UWB beacon does not answer | Humanitarian mode: reports to the medical service, drops no kit | No kit is lowered to an unverified person |
| `dos-personas` | Another person lies next to the casualty | The beacon's one-time challenge identifies the right one, delivered at 11.1 min | Thermal alone is not enough |
| `enganche` | The winch cable snags on the way down | Raises and retries (twice), delivered at 11.3 min | Winch fault handling |
| `arbol` | Casualty at 15 km under a tree with branches up to 12 m | The sweep finds a clear gap 6 m away; the drone moves over it and the kit is delivered at 11.1 min, lands with 1195 Wh (63 %) | The cable does not go through the branches |
| `arbol-sin-lidar` | The same tree, with the LiDAR broken | No height and no sweep. The kit is lowered where the casualty is, the cable snags 3 times, the winch retracts and the drone returns: not delivered, lands with 1206 Wh (64 %) | A broken sensor gives no invented values, and the winch does not insist forever |
| `zanja` | Casualty at 15 km in a 1.5 m ditch | The altimeter reads 21.5 m, not 20 m; the kit touches down at 0.2 m/s, delivered at 11.1 min, lands with 1189 Wh (63 %) | The winch slows down for the real ground, not the expected one |

## Process faults (the QNX demos)

On QNX these send a real `SIGKILL` to a process two minutes into the cruise. HAM restarts it. On the PC the kill is simulated.

| Scenario | Killed process | Result | What it shows |
|---|---|---|---|
| `matar-ia` | `ia` | Restarted, asks again where the wound is, delivered at 13.6 min | A crash in a non-flight component does not touch the flight |
| `matar-radio` | `radio` | Restarted, link resumes, delivered at 13.6 min | Queued uplink orders are lost and repeated by the command post |
| `matar-vuelo` | `vuelo` | The Pixhawk keeps flying the last order; restarted `vuelo` reads it from shared memory and resumes, delivered at 13.6 min | The flight link survives its own crash |

The tourniquet kill is part of `hemorragia20` (45 s after the cuff goes on, on QNX).

## Kit codes

| Code | Item |
|---|---|
| M1 | CAT tourniquets |
| M2 | Inflatable tourniquet with pressure control (229 mmHg thigh, 140 mmHg arm) |
| M3 | Haemostatic gauze |
| M4 | Dressings |
| A5 | Nasopharyngeal airway |
| R6 | Chest seals and decompression needle |
| C7 | Freeze-dried plasma |
| H8 | Blanket |

## Adding a scenario

1. Add a row to `CASOS[]` in [`src/casos.c`](../software/src/casos.c). The fields are documented in [`include/casos.h`](../software/include/casos.h).
2. If it needs new behaviour of the outside world, add it to [`src/escena.c`](../software/src/escena.c).
3. Run `make sim` and check the new line. `medjay -h` on QNX lists it automatically.
4. If it exercises new code, add a test to [`test/pruebas.c`](../software/test/pruebas.c).
