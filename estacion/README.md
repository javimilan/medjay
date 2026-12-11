# Estación de tierra

Pantalla del puesto de mando y del médico de la base. Enseña en directo lo que hace el dron y deja dar las órdenes que corresponden a personas.

> **Estado (07-12-2026):** funciona de punta a punta con QNX en QEMU, con la identidad de MedJay: negro, un solo rojo para el herido, las alarmas y la acción principal, Archivo y JetBrains Mono servidas desde `assets/`. Falta el 3D del ala, si da tiempo.

## Cómo va

```
QNX (QEMU)                                  PC
proceso estacion ── /dev/ser2 ── QEMU ── 127.0.0.1:5556 ── servidor.py ── http://127.0.0.1:8080
                    JSON, una línea por mensaje
```

- **Línea serie:** dentro de QNX, el proceso `estacion` (`software/qnx/estacion.c`) usa la segunda línea serie, como haría un módem de telemetría.
  - **Salida:** fase, telemetría, constantes, navegación, enlace, kit, búsqueda, cofre, torniquete y eventos.
  - **Entrada:** las órdenes.
- **Las órdenes pasan por la radio del dron:** suben como `MSG_SUBIDA` y entran por la radio (`src/enlace.c`). Si el enemigo la inhibe, esperan en cola.
- **Firma del médico:** «Autorizar aflojarlo» lleva la firma de la clave del médico (HMAC). El torniquete no obedece una orden sin firma.

## Usarla

En una terminal, desde la raíz del repositorio:

```
python estacion/servidor.py
```

En otra, desde `software/`, arranca QNX y lanza un caso:

```
python qnx/imagen/qemu.py -c "medjay -x 20 -m veto"
```

Abre http://127.0.0.1:8080.

**Sin QEMU, con un dron de mentira:** `python estacion/simulador.py` escucha en 127.0.0.1:5556 como QEMU y saca las mismas líneas JSON que el proceso `estacion` para una misión parecida a `hemorragia20` a ×20. Contesta a las órdenes, también a las de pruebas. `--sin-tiempo-real` imita `medjay -n` (la carga congela el lazo) y `--sin-pruebas` imita `medjay` sin `-p`. Las cifras son inventadas: sirve para diseñar y probar la página, no para el vídeo.

**Sin QEMU, con un estado guardado:** `python estacion/servidor.py --foto estado.json` sirve un estado guardado (el JSON de `/estado`). Sirve para trabajar el diseño o para capturas. Con `/?foto` la página lee una sola vez y no deja el flujo abierto, que es lo que necesita un navegador sin ventana.

**Modo manual (`medjay -m`):** el veto, la confirmación del kit y la revocación del monitor no los hace la escena, los das tú desde la página. Sin `-m`, la escena hace de mando y de médico, y la página solo mira.

**Pruebas para la demo (`medjay -p`):** el panel «Procesos vigilados por HAM» enseña un botón «Matar» en cada proceso crítico (torniquete, vuelo, radio, ia y navegacion) y otro para saturar la CPU 20 s con `carga`. Los ejecuta el proceso `estacion` dentro de QNX: un `SIGKILL` de verdad, que HAM tiene que levantar, y `carga` lanzado con `posix_spawn`. No son órdenes del mando y no pasan por la radio. Sin `-p` se ignoran y el registro lo dice. Con la política de seguridad obligatoria, `estacion` no tiene permiso para lanzar procesos: la carga falla con un aviso, que también es una forma de enseñar la política.

```
python qnx/imagen/qemu.py -c "medjay -x 20 -p hemorragia20"
```

## Lo que enseña

- **Tiempo real del torniquete.** Cada medio segundo, el peor retraso al despertar del lazo de 50 Hz y la media, en escala logarítmica, con la línea de 20 ms (un ciclo entero); y los ciclos hechos y perdidos desde que arrancó el proceso de control. Mientras `carga` satura la CPU, todo lo que tiene prioridad normal se para, también este enlace: la página avisa del apagón y, cuando vuelven los datos, cuenta qué hizo el lazo mientras tanto (por ejemplo: 1.000 ciclos, 0 perdidos, 7,3 ms de peor retraso; o, con `medjay -n`, congelado 20 s).
- **Procesos vigilados por HAM.** Pid, arranques y si está vivo, cada segundo, de la tabla de procesos en memoria compartida. Cuando uno vuelve a arrancar, sale en el registro.
- **Informe para la evacuación.** Se rellena solo con lo que ha medido el dron:
  - **Petición de evacuación de 9 líneas.** Lugar en MGRS, verificado con la baliza UWB si se pudo, indicativo, prioridad (de la urgencia de la IA y la zona de la herida), equipo especial (grúa si el LiDAR ve ramas o cables encima), camilla o a pie, seguridad (enemigo si hubo guerra electrónica), marcado (la baliza), nacionalidad (monitor propio verificado o modo humanitario) y terreno (lo que midió el LiDAR).
  - **Parte MIST para el hospital.** Mecanismo, lesiones, constantes al aviso y ahora, y tratamiento: el kit con lo que lleva cada compartimento, cuándo llegó el cofre, el torniquete y la temperatura del plasma.
  - **Copiar e imprimir.** «Copiar el informe» lo deja en texto para pegarlo en un chat o un correo, e «Imprimir» saca solo el informe. Es un borrador del dron: el médico lo revisa antes de mandarlo.

Probado el 03-12-2026: caso `veto` en manual. El veto pulsado en la página llega por la línea serie, pasa por la radio del dron y la misión queda vetada.

## Mensajes

| `k` | Qué es |
|---|---|
| `hola` | caso y velocidad de la misión, al arrancar |
| `estado` | fase de la misión y caso |
| `tel` | posición, altura, velocidad, batería y potencia (2 por segundo) |
| `vit` | constantes del soldado |
| `aviso` | aviso válido (soldado, posición, gravedad) |
| `nav` | con qué se sitúa el dron, incertidumbre, GPS suplantado |
| `enlace` | si la radio está inhibida, órdenes en cola, tiempo en el aire del aviso LoRa |
| `kit` | material propuesto por la IA |
| `respuesta` | dónde dice el compañero que está la herida |
| `loc` | resultado de la búsqueda (baliza verificada, humanitario o nadie) |
| `cofre` | cabrestante, tensión del cable y temperatura del plasma |
| `lidar` | altura real al suelo, hueco para el cable (encima, a un lado o ninguno), a cuántos metros y segundos de emisión a 905 nm |
| `pregunta` | lo que la IA pregunta por el altavoz |
| `en_suelo` | el cofre ha tocado el suelo |
| `torniquete` | orden de inflar o desinflar y presión objetivo |
| `tq` | presión del torniquete y alarmas; y del lazo: `rt` (1 con `SCHED_SPORADIC`), `rm` y `rx` (retraso medio y máximo al despertar en µs desde el mensaje anterior), `cic` y `pd` (ciclos hechos y perdidos desde que arrancó el proceso) |
| `sis` | cada segundo: `pruebas` (si medjay lleva -p), `ham` (si los vigila HAM), `carga` (si hay una en marcha) y, por proceso vigilado, `pid`, `a` (arranques) y `vivo` |
| `ev` | cada evento de la caja negra, y los de la propia estación (pruebas y procesos que vuelven a arrancar) |

Órdenes que acepta: `{"cmd":"veto"}`, `{"cmd":"confirmar"}`, `{"cmd":"revocar","soldado":17}` y `{"cmd":"aflojar"}`. Con `medjay -p`, también `{"cmd":"matar","proc":"ia"}` (solo los cinco vigilados) y `{"cmd":"carga","s":20}` (de 1 a 60 s).
