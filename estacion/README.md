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

**Sin QEMU:** `python estacion/servidor.py --foto estado.json` sirve un estado guardado (el JSON de `/estado`). Sirve para trabajar el diseño o para capturas. Con `/?foto` la página lee una sola vez y no deja el flujo abierto, que es lo que necesita un navegador sin ventana.

**Modo manual (`medjay -m`):** el veto, la confirmación del kit y la revocación del monitor no los hace la escena, los das tú desde la página. Sin `-m`, la escena hace de mando y de médico, y la página solo mira.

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
| `tq` | presión del torniquete y alarmas |
| `ev` | cada evento de la caja negra |

Órdenes que acepta: `{"cmd":"veto"}`, `{"cmd":"confirmar"}`, `{"cmd":"revocar","soldado":17}` y `{"cmd":"aflojar"}`.
