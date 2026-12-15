<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="web/assets/logos/medjay-logo.svg">
    <source media="(prefers-color-scheme: light)" srcset="web/assets/logos/medjay-logo-negro.svg">
    <img src="web/assets/logos/medjay-logo.svg" alt="MedJay" width="420">
  </picture>
</p>

<p align="center"><b>Ningún herido espera solo.</b></p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-Apache--2.0-blue.svg" alt="Licencia: Apache-2.0"></a>
  <img src="https://img.shields.io/badge/QNX-8.0-0b0c0b" alt="QNX 8.0">
  <img src="https://img.shields.io/badge/C-11-00599C?logo=c&logoColor=white" alt="C11">
  <a href="https://github.com/javimilan/medjay/actions/workflows/ci.yml"><img src="https://github.com/javimilan/medjay/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <img src="https://img.shields.io/badge/QNX%20Global%20Hackathon%202026-Robotics%20%26%20Medical-e5261c" alt="QNX Global Hackathon 2026, Robotics and Medical">
  <a href="README.md"><img src="https://img.shields.io/badge/lang-en-lightgrey.svg" alt="Read in English"></a>
</p>

<p align="center">
  <a href="https://medjay-dron.pages.dev">Web</a> ·
  <a href="docs/ARCHITECTURE.md">Documentación</a> ·
  <a href="docs/CODELAB.md">Codelab</a> ·
  <a href="https://youtu.be/IIpTPFJjnkM">Vídeo</a> ·
  <a href="README.md">English</a>
</p>

> La documentación técnica de `docs/` está en inglés. Los comentarios del código y lo que imprimen los programas están en español.

<p align="center"><a href="https://youtu.be/IIpTPFJjnkM"><img src="docs/img/video.jpg" alt="Vídeo de la demo: tomas reales de QNX 8.0 en QEMU. Se mata el proceso de la IA y HAM lo levanta, se satura la CPU y el lazo del torniquete no pierde ni un ciclo, y la política de seguridad rechaza un proceso secuestrado" width="100%"></a></p>
<p align="center"><a href="https://youtu.be/IIpTPFJjnkM"><b>▶ Mira la demo de 2 minutos en YouTube</b></a> · <a href="docs/video/medjay-demo.mp4">MP4 en este repositorio</a></p>
<p align="center">En inglés, con subtítulos</p>

Todo lo que sale en el vídeo es una toma real: QNX 8.0 en QEMU con virtualización por hardware, la estación de tierra grabada en directo y la consola de QNX tal como salió. Las tomas aceleradas lo indican. Los registros de la consola: [`docs/qemu/2026-12-15-*`](docs/qemu).

## Qué es

MedJay 2.0 es un concepto de dron médico autónomo para atender a heridos en el frente. El monitor de muñeca de un soldado detecta una hemorragia grave y manda un aviso corto, firmado y cifrado. El puesto de mando tiene 30 segundos para vetarlo; si nadie lo veta, el dron despega solo, localiza al herido con GPS, cámara térmica y una baliza UWB, y le baja sin aterrizar un cofre MARCH de 2,3 kg con un cabrestante de 20 m. Antes de bajarlo, un LiDAR mide la altura real y busca un hueco libre de ramas y cables. Dentro va un torniquete inflable que un lazo de control en tiempo real mantiene a 229 mmHg y que solo se afloja con la firma de un sanitario.

El dron es un ala volante VTOL de 3,2 m con cuatro ventiladores de despegue escondidos dentro del ala, tapados por lamas que se cierran en crucero. Vuela a 120 km/h y tiene un radio de unos 54 km con un 20 % de reserva de energía.

El ordenador de misión lleva **QNX 8.0**. El software está escrito en C11 y repartido en 18 programas que solo se hablan por paso de mensajes de QNX. Una política de seguridad de QNX da a cada proceso su propio tipo y solo le deja llegar a los procesos con los que habla. Las mismas piezas en C compilan también con GCC en un PC, donde van en un solo programa y simulan los 27 casos de misión.

| Cifra | Valor | De dónde sale |
|---|---|---|
| Del aviso al cofre en el suelo, herido a 20 km | 13,6 min | simulación (`hemorragia20`) |
| Radio con un 20 % de reserva | 54,4 km sin viento, 49,5 km con 10 m/s | simulación (`sim_mision radio`) |
| Torniquete hasta 229 mmHg | 7,6 s, y después el 99,7 % del tiempo a ±10 mmHg | simulación (`hemorragia20`) |
| Programas de QNX | 18 (17 en cada misión, supervisor incluido, más `carga`, que satura la CPU) | [`software/qnx/`](software/qnx) |
| Pruebas automáticas | 65, todas en verde | [`software/test/pruebas.c`](software/test/pruebas.c) |
| Casos de misión | 27 | [`software/src/casos.c`](software/src/casos.c) |

Las cifras del dron salen del diseño y de la simulación. Faltan el banco de empuje y el vuelo.

<p align="center">
  <img src="docs/img/despegue.jpg" alt="El ala con las lamas de los cuatro ventiladores abiertas para despegar en vertical" width="32%">
  <img src="docs/img/cofre.jpg" alt="El dron suspendido mientras el cabrestante baja el cofre al suelo" width="32%">
  <img src="docs/img/kit.jpg" alt="El cofre MARCH abierto con torniquetes, gasas, plasma liofilizado y manta" width="32%">
</p>

<p align="center">
  <img src="docs/img/bosque.jpg" alt="El ala con camuflaje de bosque, en crucero sobre un bosque" width="32%">
  <img src="docs/img/atardecer.jpg" alt="El ala con camuflaje de noche, en crucero sobre un bosque al atardecer" width="32%">
  <img src="docs/img/estudio.jpg" alt="El ala sobre sus patines en un estudio oscuro, con contraluz rojo" width="32%">
</p>

<p align="center"><img src="docs/img/vistas.jpg" alt="Planta, alzado, perfil y vista 3/4 a la misma escala: 3.200 mm de envergadura, 540 mm de alto sobre los patines y 1.450 mm de largo" width="100%"></p>

<p align="center"><a href="docs/video/rescate.mp4"><img src="docs/img/rescate.jpg" alt="Escena renderizada de 8 segundos: el dron, quieto sobre un bosque arrasado entre la niebla, baja el cofre con el cable hasta un herido y su compañero" width="100%"></a></p>

<p align="center"><sub>Hechos en Blender con el mismo modelo 3D de la <a href="https://medjay-dron.pages.dev/diseno">página del diseño</a> y sus dos camuflajes. El clip de 8 segundos (pulsa la imagen) es una escena renderizada, no una grabación de vuelo: el dron todavía no está construido.</sub></p>

## Pruébalo con un comando

Hacen falta GCC y GNU Make. En Windows, [GCC de WinLibs](https://winlibs.com) (`winget install BrechtSanders.WinLibs.POSIX.UCRT`) desde Git Bash, donde Make se llama `mingw32-make`.

```sh
git clone https://github.com/javimilan/medjay.git && cd medjay
make demo                # Linux y macOS
mingw32-make demo        # Windows (Git Bash)
```

`make demo` compila, pasa las 65 pruebas, ejecuta los 27 casos y enseña todos los eventos de una misión. Se elige con `make demo SCENARIO=matar-ia`. Salida recortada:

```text
65 bien, 0 mal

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

     425.8 s  [escena] Se mata el proceso «ia» en pleno vuelo
     955.3 s  La IA propone M1 M2 M3 M4 C7 H8 (urgencia inmediata)
     955.3 s  Por qué: hemorragia; shock; pierna; FC 142, PAS 78, SpO2 94%
    1014.2 s  Cofre en el suelo junto al herido; recoge el cable
Resultado: entregado
```

Cada caso deja una caja negra a prueba de manipulaciones en `software/out/caja_negra_<caso>.log`.

Para ejecutar el mismo código como procesos de QNX dentro de QEMU, sigue el [Codelab](docs/CODELAB.md).

## Compilar y arrancar en QNX

| | |
|---|---|
| Versión de QNX | QNX SDP 8.0, con el paquete High Availability Manager |
| Destino | QEMU, x86_64 |
| Herramientas | `qcc -Vgcc_ntox86_64`, `mkifs`, GNU Make, QEMU, Python 3 |
| Probado en | Windows 11 con Git Bash y QEMU de MSYS2 |

```sh
source ~/qnx800/qnxsdp-env.sh        # donde tengas instalado el SDP
cd software
make QNX=1 imagen                    # 18 programas + imagen de arranque bin/qnx/x86_64/medjay.ifs
python qnx/imagen/qemu.py            # arranca QNX en QEMU y abre su consola
```

En el prompt de QNX, `medjay -x 20 hemorragia20` hace una misión entera a 20x. Con la política de seguridad aplicada: `make QNX=1 imagen-segura` y luego `python qnx/imagen/qemu.py -i bin/qnx/x86_64/medjay-segura.ifs`. Paso a paso y con lo que debe salir en cada comando: [Codelab](docs/CODELAB.md), pasos 4 a 11.

## Cómo funciona

En QNX cada pieza va en su propio proceso, registrado como `medjay_<pieza>` con `name_attach()`. Publicar un mensaje es hacer un `MsgSend()` a cada destinatario de la tabla de rutas ([`src/rutas.c`](software/src/rutas.c)). En cada proceso, un hilo receptor solo hace `MsgReceive()` y contesta al momento, así que dos procesos que se mandan mensajes nunca se bloquean. El supervisor `medjay` lo lanza todo y le pide al High Availability Manager (HAM) de QNX que levante los procesos críticos si caen.

```mermaid
flowchart LR
    subgraph SUP[Supervisor]
        medjay["medjay<br/>posix_spawn, HAM"]
    end
    subgraph CRIT[Críticos, los levanta HAM]
        torniquete["torniquete<br/>SCHED_SPORADIC prio 50<br/>5 ms cada 20 ms"]
        vuelo["vuelo<br/>SCHED_SPORADIC prio 45"]
        radio[radio]
        ia[ia]
        navegacion[navegacion]
    end
    subgraph MIS[Misión]
        mision[mision]
        aviso[aviso]
        buscador[buscador]
        cofre[cofre]
        registro["registro<br/>caja negra SHA-256"]
        estacion[estacion]
    end
    subgraph HW[Hardware simulado]
        pixhawk["pixhawk<br/>resource manager /dev/pixhawk"]
        lidar["lidar<br/>resource manager /dev/lidar"]
        manguito["manguito<br/>vigilancia de 100 ms"]
    end
    subgraph WORLD[Mundo simulado]
        monitor["monitor<br/>muñeca del soldado"]
        escena["escena<br/>mando, médico, enemigo"]
    end

    medjay -. lanza y vigila .-> CRIT
    monitor -- "aviso de 20 bytes" --> aviso
    aviso -- aviso válido --> mision
    mision -- órdenes de vuelo --> vuelo
    vuelo -- "MAVLink v2 con read/write" --> pixhawk
    vuelo -- telemetría --> mision
    vuelo -- GPS y cámara --> navegacion
    navegacion -- con qué se sitúa --> mision
    ia -- kit propuesto --> mision
    mision -- búsqueda --> buscador
    buscador -- "reto UWB" --> monitor
    buscador -- "altura y hueco, read/write" --> lidar
    mision -- cabrestante --> cofre
    escena -- inflar --> torniquete
    torniquete -- "MsgSend cada 20 ms" --> manguito
    radio -- "órdenes del suelo, firma del médico" --> mision
    estacion -- "subida por /dev/ser2" --> radio
    mision -- eventos --> registro
```

Procesos, los 30 tipos de mensaje, el LiDAR, la política de seguridad, tiempos y fallos: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Por qué QNX

Cada fila enlaza con el código que usa esa función. La lista completa, con cómo se probó cada una, está en [docs/QNX-EVIDENCE.md](docs/QNX-EVIDENCE.md).

| Función de QNX | Dónde | Para qué le sirve al dron |
|---|---|---|
| Paso de mensajes (`MsgSend`, `MsgReceive`, `MsgReply`) | [`src/bus_qnx.c`](software/src/bus_qnx.c#L95-L123), [`src/bus_qnx.c`](software/src/bus_qnx.c#L190-L208) | 30 tipos de mensaje entre procesos aislados, síncronos y por copia, sin memoria mutable compartida |
| Servicio de nombres (`name_attach`, `name_open`) | [`src/bus_qnx.c`](software/src/bus_qnx.c#L141), [`qnx/manguito.c`](software/qnx/manguito.c#L76) | Los procesos se encuentran por nombre y se reconectan tras un reinicio |
| Resource manager | [`qnx/pixhawk.c`](software/qnx/pixhawk.c#L215-L226), [`qnx/lidar.c`](software/qnx/lidar.c#L64-L77) | La controladora aparece como `/dev/pixhawk` y habla MAVLink v2, como un puerto serie de verdad. El LiDAR aparece como `/dev/lidar` |
| `SCHED_SPORADIC` | [`qnx/torniquete.c`](software/qnx/torniquete.c#L122-L140), [`qnx/vuelo.c`](software/qnx/vuelo.c#L180-L192) | El lazo del torniquete tiene 5 ms de CPU garantizados cada 20 ms y baja a prioridad 8 si se pasa |
| High Availability Manager | [`qnx/medjay.c`](software/qnx/medjay.c#L94-L110) | `torniquete`, `vuelo`, `radio`, `ia` y `navegacion` se reinician si mueren |
| Memoria compartida (`shm_open`, `mmap`) | [`qnx/comun.c`](software/qnx/comun.c#L191-L199), [`qnx/torniquete.c`](software/qnx/torniquete.c#L154-L174) | El control del torniquete reiniciado lee su último estado y sigue apretando |
| Tiempos de espera del núcleo (`TimerTimeout`) | [`qnx/manguito.c`](software/qnx/manguito.c#L84-L85) | El manguito cierra la válvula si el control calla 100 ms |
| Lanzar procesos (`posix_spawn`) | [`qnx/medjay.c`](software/qnx/medjay.c#L51-L60) | Un supervisor arranca y para todos los procesos de la misión |
| Imagen de arranque propia (`mkifs`) | [`qnx/imagen/medjay.build`](software/qnx/imagen/medjay.build) | Núcleo, drivers, HAM y los 18 programas en una sola imagen, sin disco |
| Driver serie (`devc-ser8250`) | [`qnx/imagen/medjay.build`](software/qnx/imagen/medjay.build#L26), [`qnx/estacion.c`](software/qnx/estacion.c#L282-L285) | Enlace con la estación de tierra por `/dev/ser2`, como un módem de telemetría |
| Carga `SCHED_FIFO` | [`qnx/carga.c`](software/qnx/carga.c#L51) | Satura la CPU para demostrar que el lazo de tiempo real sigue corriendo |
| Políticas de seguridad (`secpol`) | [`qnx/comun.c`](software/qnx/comun.c#L140), [`qnx/imagen/medjay.secpol`](software/qnx/imagen/medjay.secpol) | Cada proceso tiene su propio tipo y solo puede conectar con los procesos a los que manda mensajes. Una IA tomada no llega a la controladora de vuelo ni al torniquete |

## Casos

Los 27 se ejecutan en el PC con `make sim` y en QNX con `medjay -x 20 <caso>`. Los resultados son de la simulación en el PC. Están descritos en [docs/SCENARIOS.md](docs/SCENARIOS.md).

| Caso | Qué pasa | Resultado |
|---|---|---|
| `hemorragia20` | Hemorragia de muslo a 20 km; el manguito pierde aire y resbala después de ponerlo | Entregado a los 13,6 min, aterriza con el 58 % |
| `hemorragia40` | Hemorragia de muslo a 40 km | Entregado a los 23,6 min, 34 % |
| `hemorragia50` | Hemorragia de muslo a 50 km | Entregado a los 28,6 min, 23 % |
| `hemorragia55` | Hemorragia a 55 km, más allá de la batería | Rechazado antes de despegar |
| `viento` | Hemorragia a 40 km con 10 m/s de viento | Entregado a los 32,1 min, 30 % |
| `neumotorax` | Neumotórax a tensión a 15 km | Entregado, kit A5 R6 H8 |
| `shock` | Herida en la ingle y shock a 30 km | Entregado, kit M3 M4 R6 C7 H8 (sin torniquete) |
| `torso` | Hemorragia en el tronco a 20 km | Entregado, kit M4 C7 H8 (sin torniquete) |
| `falsa-alarma` | Pulso alto por esfuerzo físico | No hay aviso |
| `cancelado` | El soldado cancela durante los 15 s de vibración | No hay aviso |
| `falsificado` | Aviso firmado con una clave ajena | Rechazado |
| `repetido` | El enemigo repite un aviso grabado | Repetición rechazada, se entrega al aviso real |
| `veto` | El puesto de mando veta el despegue | Vetado |
| `cebo` | Monitor capturado usado de cebo, revocado en vuelo | Aborta y vuelve |
| `suplantacion` | GPS falso en crucero | Lo detecta, pasa a navegación visual y entrega |
| `noche-sin-gps` | De noche y con el GPS inhibido, sin cámara | Navega a estima y vuelve cuando no sabe dónde está |
| `inhibicion` | Radio inhibida después del aviso | Las órdenes esperan en cola; actúa sin el médico a los 90 s |
| `humanitario` | Contacto térmico sin respuesta de la baliza | Modo humanitario, no baja material |
| `dos-personas` | Hay otra persona al lado del herido | La baliza dice cuál es |
| `enganche` | Se engancha el cable del cabrestante | Reintenta y entrega |
| `sin-medico` | Nadie confirma el kit | Actúa solo a los 90 s |
| `arbol` | Herido debajo de un árbol | El LiDAR encuentra un hueco libre a 6 m y entrega |
| `arbol-sin-lidar` | El mismo árbol, con el LiDAR averiado | El cable se engancha 3 veces, el cabrestante lo recoge: no entrega |
| `zanja` | Herido en una zanja de 1,5 m | El altímetro mide 21,5 m, no 20, y entrega |
| `matar-ia` | `SIGKILL` al proceso de la IA en crucero | Se reinicia, vuelve a preguntar y entrega |
| `matar-radio` | `SIGKILL` al proceso de la radio | HAM lo levanta en QNX y entrega |
| `matar-vuelo` | `SIGKILL` al proceso de vuelo | La Pixhawk sigue volando, HAM lo levanta y entrega |

## Pruebas

```sh
make test               # o: mingw32-make test
```

[`software/test/pruebas.c`](software/test/pruebas.c) tiene 65 comprobaciones en 17 grupos: SHA-256 y HMAC con los vectores oficiales (FIPS 180, RFC 4231), el aviso de 20 bytes (repeticiones, falsificación, bits cambiados, cifrado), triaje, energía, el lazo del torniquete (con una caída del control de 0,4 s), tramas MAVLink v2 comparadas byte a byte con `pymavlink`, la Pixhawk simulada, GPS falso, radio inhibida, la baliza UWB, el cabrestante, el LiDAR y la caja negra. El [flujo de CI](.github/workflows/ci.yml) las compila y las pasa en Ubuntu en cada push.

La compilación para QNX (`make QNX=1 imagen`) necesita el SDP de QNX y no puede ir en una CI pública. Se compiló con `qcc` sin avisos y se probó de principio a fin en QEMU el 03-12-2026 y el 07-12-2026, la segunda vez también con la política de seguridad obligatoria; ver [docs/QNX-EVIDENCE.md](docs/QNX-EVIDENCE.md).

## Carpetas

```text
medjay/
├── software/               software del dron, C11
│   ├── include/            tipos de mensaje (mensajes.h) e interfaces (piezas.h)
│   ├── src/                piezas portables: misión, torniquete, MAVLink, aviso, caja negra...
│   │   ├── bus.c           bus en memoria para la simulación del PC
│   │   └── bus_qnx.c       el mismo bus con MsgSend/MsgReceive en QNX
│   ├── qnx/                un main() por proceso de QNX: supervisor, manguito, Pixhawk...
│   │   └── imagen/         buildfiles de mkifs, política de seguridad y lanzador de QEMU
│   ├── test/pruebas.c      las 65 pruebas
│   ├── ver/ver.html        gráficas del primer caso (lee out/datos.js)
│   └── Makefile            compilación en el PC, pruebas, simulación y QNX
├── estacion/               estación de tierra: puente en Python y página web
├── web/                    web pública (estática, Cloudflare Pages)
├── docs/                   arquitectura, pruebas de QNX, codelab, casos, registros de QEMU, renders, vídeo de la demo
├── tools/                  comprobador de enlaces y script de sincronización
├── .github/                CI y plantillas de issues y pull requests
└── Makefile                atajos: make demo, make test, make sim
```

## Qué está simulado y qué es real

| Parte | Estado |
|---|---|
| Procesos de QNX, paso de mensajes, HAM, `SCHED_SPORADIC`, resource managers, política de seguridad, imagen de arranque | **Real**: funciona en QNX 8.0 dentro de QEMU (x86_64) |
| Lógica de misión, criptografía del aviso, MAVLink v2, caja negra | **Código real**, probado en el PC y ejecutado en QNX |
| Controladora de vuelo | Pixhawk simulada (`pixhawk`) con el modelo de energía del ala; el siguiente paso es PX4 SITL |
| LiDAR | Simulado (`lidar`, resource manager en `/dev/lidar`): altímetro de 1535 nm y un escáner de 905 nm basado en el LightWare SF45/B |
| Manguito, bomba, válvula y sensor de presión | Simulados (`manguito`); fisiología simplificada, pendiente de revisión médica |
| Soldado, constantes, GPS, cámara, radio, enemigo, tiempo | Simulados (`monitor`, `escena` y el mundo compartido en `/dev/shmem/medjay_mundo`) |
| Cifras de tiempo real | Medidas en QEMU con virtualización por hardware (WHPX) en un PC de sobremesa, no en el ordenador del dron. Con las dos CPU saturadas 20 s, el lazo del torniquete con `SCHED_SPORADIC` no perdió ninguno de 8260 ciclos (7,3 ms de retraso máximo); con prioridad normal se congeló 19,98 s. [Log](docs/qemu/2026-12-07-tiempo-real-whpx.txt) |
| Dron | Solo diseño y renders. Faltan banco de empuje, maqueta y prototipo |
| Claves | Claves fijas de demostración en [`src/claves.c`](software/src/claves.c), solo para que las pruebas den siempre lo mismo |

## Próximos pasos

Hecho para el hackathon: los 18 programas de QNX, los reinicios con HAM, la planificación esporádica, los resource managers de la Pixhawk y del LiDAR, la imagen de arranque, la política de seguridad obligatoria, 27 casos, 65 pruebas y una estación de tierra rediseñada con un panel del LiDAR para los últimos metros, un panel en directo del tiempo real del torniquete y de los procesos que vigila HAM, y un informe de evacuación automático (petición de 9 líneas y parte MIST).

Después, sin prometerlo:

- Repetir la medida del retraso del lazo en hardware de verdad, una Raspberry Pi 4 (`make QNX=1 ARCH=aarch64le procesos`), con y sin `carga`.
- Cambiar la Pixhawk simulada por PX4 SITL; `vuelo` ya habla MAVLink y no cambia.
- Revisión médica de los modelos de constantes y del manguito.
- Mapa táctico en la estación de tierra.
- Banco de empuje, maqueta a escala 1:2 y prototipo del dron.

## Equipo

| | |
|---|---|
| Javier Milán | Ingeniería mecánica: diseño del dron, misión y control del torniquete |
| Alejandro Palanca | Telecomunicaciones: procesos de QNX, radio y aviso cifrado |
| Marc Rausell | Biotecnología: constantes, triaje y contenido del cofre |
| Arnau Miquel | Multimedia: marca, estación de tierra y vídeo |

## La web

`web/` es una web estática sin paso de compilación, publicada en [medjay-dron.pages.dev](https://medjay-dron.pages.dev) con Cloudflare Pages. `npm install`, después `npm run dev` para verla en local y `npm run deploy` para publicarla (requiere `npx wrangler login`).

## Seguridad y uso ético

MedJay es un concepto para un hackathon. **No es un producto sanitario certificado** y nunca ha volado. Su fin es humanitario y defensivo: primeros auxilios para los heridos, con un modo humanitario para quien no es de los nuestros. No lleva armas y no usa el emblema de la cruz roja. Lee [ETHICAL-USE.md](ETHICAL-USE.md) antes de reutilizar este trabajo y [SECURITY.md](SECURITY.md) para avisar de una vulnerabilidad.

## Licencia

[Apache License 2.0](LICENSE). No se redistribuye ningún archivo propietario de QNX: aquí solo hay código fuente, el buildfile de `mkifs` y scripts. Para compilar para QNX hace falta una instalación propia del SDP 8.0 de QNX. Para citar este trabajo, usa [CITATION.cff](CITATION.cff).
