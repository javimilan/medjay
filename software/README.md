# Software del dron médico (MedJay 2.0)

Código en **C11**. Las mismas piezas funcionan de dos maneras:

- **En el PC:** todas en un programa que simula las misiones (`src/sim_mision.c`), con un bus en memoria.
- **En QNX 8.0:** cada pieza en su propio proceso, que se habla con los demás por paso de mensajes. Ver [qnx/README.md](qnx/README.md).

> **Estado (07-12-2026):** está programado todo lo que cuentan las presentaciones, más el LiDAR; la tabla de abajo dice qué pieza lo hace. Hay 65 pruebas automáticas, todas bien, y 27 casos simulados. En QNX funciona dentro de QEMU, también con la política de seguridad obligatoria.

## Qué hace cada pieza

| Pieza | Archivo | Qué hace |
|---|---|---|
| Mensajes | `include/mensajes.h` | Lo que se dicen las piezas (30 tipos) |
| Bus | `src/bus.c` / `src/bus_qnx.c` | En el PC, una cola en memoria. En QNX, `MsgSend`/`MsgReceive` con las rutas de `src/rutas.c` |
| Monitor | `src/monitor.c` | Pulso, oxígeno, tensión, respiración, temperatura y movimiento, combinados (el pulsioxímetro engaña con frío, shock o movimiento). Vibra 15 s para cancelar una falsa alarma. Contesta a la baliza UWB solo con el dron encima |
| Aviso | `src/aviso.c` | Ráfaga de 20 bytes **cifrada** (sin la clave no se sabe dónde está el herido) y **firmada**. Rechaza los avisos falsos, los repetidos y los de monitores revocados |
| Radio | `src/enlace.c` | Enlace con el mando: si lo inhiben, las órdenes esperan en cola y el dron sigue con la misión cargada. IFF para la defensa aérea propia. El aviso LoRa está 56,6 ms en el aire (fórmula de Semtech) |
| Misión | `src/mision.c` | Veto, despegue, crucero, búsqueda, confirmación del kit, entrega y vuelta. Aborta y vuelve si no le llega la energía, si no sabe dónde está o si revocan el monitor que avisó |
| Piloto | `src/piloto.c` | Lo que hace la Pixhawk con PX4: ejecuta órdenes sobre el modelo de energía del ala (`src/vuelo.c`). Distingue dónde está el dron de verdad y dónde cree estar |
| MAVLink | `src/mavlink.c` | MAVLink v2 propio, igual byte a byte que `pymavlink` |
| Navegación | `src/navegacion.c` | Compara el GPS con la cámara. Si no cuadran, GPS suplantado: pasa a navegación visual. Sin GPS ni cámara, a estima |
| Buscador | `src/buscador.c` | Térmica a 8,5 Hz (menos de 9 Hz, fuera del control de exportación) solo en los últimos metros, y baliza UWB con reto de un solo uso. Sin baliza: modo humanitario |
| Cofre | `src/cofre.c` | Cabrestante desde 20 m sin aterrizar; con la altura del LiDAR frena a 0,2 m/s en los últimos 2 m. Si el cable se engancha, reintenta; a la tercera lo recoge y no insiste. Temperatura del plasma (2-25 °C) |
| LiDAR | `src/lidar.c` | Altímetro de 1535 nm hacia abajo (eye-safe, no lo ven las gafas de visión nocturna) para la altura real sobre el suelo, una zanja o un arbusto. Escáner de 905 nm solo 2 s, en estacionario, para buscar un hueco limpio de ramas (como mucho a 8 m). Apunta cuánto ha emitido |
| IA | `src/ia.c`, `src/triaje.c` | Propone el material MARCH. Pregunta dónde está la herida y ajusta: en el tronco o la ingle no va torniquete |
| Torniquete | `src/torniquete.c` | Lazo a 50 Hz. Solo se afloja con la firma de un sanitario. Avisa a las 2 h |
| Caja negra | `src/registro.c` | Cada evento con SHA-256 encadenado: si alguien toca una línea, se nota |
| Escena y mundo | `src/escena.c`, `src/casos.c`, `src/mundo.c` | Los de fuera (mando, médico, compañero, enemigo, defensa aérea) y lo que pasa en el mundo, en 27 casos |
| Pruebas | `test/pruebas.c` | 65 comprobaciones |
| Gráficas | `ver/ver.html` | Dibuja `out/datos.js` (primer caso) |

## En el PC

Hace falta GCC: en Windows, `winget install BrechtSanders.WinLibs.POSIX.UCRT`. Se ejecuta desde **Git Bash**, donde `make` se llama `mingw32-make`.

```
cd software
mingw32-make prueba            # las 65 pruebas
mingw32-make sim               # los 27 casos, con su resumen
./bin/sim_mision suplantacion  # un caso con todos sus eventos
./bin/sim_mision radio         # radio máximo según el viento
```

Cada caso deja su caja negra en `out/caja_negra_<caso>.log`.

## Qué dice la simulación (07-12-2026)

| Caso | Resultado |
|---|---|
| Hemorragia a 20 / 40 / 50 km | Cofre en el suelo 13,6 / 23,6 / 28,6 min después del aviso; aterriza con el 58 / 34 / 23 % |
| Hemorragia a 55 km | Rechazada: no cabe. Radio máximo: **54,4 km** sin viento, 49,5 km con 10 m/s |
| Neumotórax · ingle · tronco | Kit A5 R6 H8 · M3 M4 R6 C7 H8 · M4 C7 H8 (sin torniquete donde no sirve) |
| Falsa alarma · cancelado · falsificado · repetido | No sale el dron, o se rechaza el aviso |
| Cebo (monitor revocado en vuelo) | Aborta y vuelve |
| GPS suplantado | Lo detecta, pasa a la cámara y entrega |
| De noche y sin GPS | Navega a estima, ya no sabe dónde está y vuelve |
| Radio inhibida · sin médico | Nadie confirma: actúa a los 90 s |
| Baliza que no contesta | Modo humanitario: avisa al servicio sanitario y no baja material |
| Dos personas · cable enganchado | La baliza dice cuál es · reintenta y entrega |
| Matar la IA | Vuelve sin memoria, pregunta otra vez y entrega |
| Herido bajo un árbol | Con LiDAR: ve las ramas, baja el cofre en un hueco a 6 m y entrega. Sin LiDAR: el cable se engancha 3 veces y no entrega |
| Herido en una zanja | El altímetro mide la altura real (21,5 m) y el cofre toca a 0,2 m/s |

**Torniquete:** llega a 229 mmHg en 7,6 s y está el 99,7 % del tiempo a ±10 mmHg. Cuando el manguito resbala 50 mmHg, queda 1,4 s por debajo de la oclusión. Ese tiempo lo marca la bomba (unos 20 mmHg/s), no el control: para bajarlo hace falta más bomba o un depósito de aire.

Las curvas de constantes y el modelo del manguito son simplificados: Marc tiene que revisarlos.

## En QNX

Ver [qnx/README.md](qnx/README.md): 18 procesos, HAM, `SCHED_SPORADIC`, *resource managers* de la Pixhawk y del LiDAR, política de seguridad (`secpol`), imagen de arranque propia y cómo ejecutarlo en QEMU. La estación de tierra está en [../estacion/](../estacion/README.md).
