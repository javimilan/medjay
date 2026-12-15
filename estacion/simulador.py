#!/usr/bin/env python3
"""simulador.py: un dron de mentira para trabajar en la estación de tierra sin QEMU.

    python estacion/simulador.py                     # escucha en 127.0.0.1:5556, como QEMU
    python estacion/simulador.py --sin-tiempo-real   # como «medjay -n»: la carga congela el lazo
    python estacion/simulador.py --sin-pruebas       # como «medjay» sin -p: no deja matar ni cargar

Después, en otra terminal, `python estacion/servidor.py` y http://127.0.0.1:8080.

Saca las mismas líneas JSON que el proceso `estacion` de QNX
(software/qnx/estacion.c) para una misión parecida a «hemorragia20» a ×20, y
contesta a las órdenes de la página (veto, confirmar, revocar, aflojar y, con
pruebas, matar y carga). Las cifras son inventadas y verosímiles: sirve para
diseñar y probar la página, no para medir nada. Lo que se enseña en el vídeo y
en la demo sale de QNX de verdad.

Solo biblioteca estándar de Python.
"""
import argparse
import json
import random
import select
import socket
import sys
import time

BASE = (48.5, 35.0)
HERIDO = (48.6271, 35.1912)          # unos 20 km al nordeste de la base
UTIL_WH = 1887
FASES = ["standby", "veto countdown", "take-off", "transition to wing", "outbound cruise",
         "arrival and casualty search", "waiting for kit confirmation", "lowering the kit",
         "transition to wing", "return cruise", "landing", "done", "vetoed", "rejected"]
VIGILADOS = ["torniquete", "vuelo", "radio", "ia", "navegacion"]
# cómo se enseñan a una persona (el nombre interno no cambia)
NOMBRE = {"torniquete": "tourniquet", "vuelo": "flight", "radio": "radio", "ia": "ai", "navegacion": "navigation"}
CASO = "bleed20"

# (segundo de misión, fase): el guion de un caso sin sorpresas
GUION = [(0, 0), (20, 1), (50, 2), (80, 3), (100, 4), (700, 5), (735, 6), (790, 7), (880, 8),
         (900, 9), (1500, 10), (1560, 11)]


def mezcla(a, b, f):
    return a + (b - a) * max(0.0, min(1.0, f))


class Dron:
    def __init__(self, conexion, velocidad, tiempo_real, pruebas):
        self.c = conexion
        self.vel = velocidad
        self.tiempo_real = tiempo_real
        self.pruebas = pruebas
        self.t0 = time.monotonic()
        self.fase = -1
        self.guion = list(GUION)
        self.t_extra = 0.0                    # segundos de misión que se adelanta al confirmar
        self.aviso = self.kit = self.loc = self.respuesta = False
        self.cofre_t = None                   # cuándo empezó a bajar el cofre
        self.entregado = False
        self.tq_activo = False
        self.tq_t0 = None                     # reloj real cuando empezó a apretar
        self.p = 0.0
        self.obj = 0.0
        self.alarma = 0
        self.ciclos = 0
        self.perdidos = 0
        self.ult = {"tel": 0, "vit": 0, "tq": 0, "sis": 0, "nav": 0, "enlace": 0, "cofre": 0}
        self.apagado_hasta = 0.0              # CPU saturada: no sale nada
        self.carga_fin = 0.0
        self.carga_s = 0
        self.procs = {n: {"pid": 40000 + 101 * i, "a": 1, "vivo": 1, "vuelve": 0.0} for i, n in enumerate(VIGILADOS)}
        self.buf = b""

    # ---- salida ----
    def linea(self, d):
        try:
            self.c.sendall((json.dumps(d, ensure_ascii=False, separators=(",", ":")) + "\n").encode())
        except OSError:
            raise SystemExit("the station has disconnected")

    def ev(self, t, pieza, txt):
        self.linea({"k": "ev", "t": round(t, 1), "pieza": pieza, "txt": txt})

    def tsim(self):
        return (time.monotonic() - self.t0) * self.vel + self.t_extra

    # ---- órdenes que llegan de la página ----
    def ordenes(self):
        while select.select([self.c], [], [], 0)[0]:
            d = self.c.recv(4096)
            if not d:
                raise SystemExit("the station has disconnected")
            self.buf += d
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                try:
                    self.orden(json.loads(l))
                except ValueError:
                    pass

    def orden(self, o):
        t, cmd = self.tsim(), o.get("cmd")
        if cmd == "veto":
            if self.fase <= 1:
                self.guion = [(t + 1, 12)]
        elif cmd == "confirmar":
            if self.fase == 6:
                self.t_extra += max(0.0, 790 - t)
        elif cmd == "revocar":
            if 2 <= self.fase <= 7:
                self.ev(t, "mision", "Monitor revoked in flight: aborting and returning")
                self.guion = [(t + 5, 8), (t + 25, 9), (t + 400, 10), (t + 460, 11)]
        elif cmd == "aflojar":
            if self.tq_activo:
                self.ev(t, "torniquete", "Medic signature valid: loosening the cuff")
                self.obj = 0.0
        elif cmd in ("matar", "carga"):
            if not self.pruebas:
                self.ev(t, "estacion", "Tests off: start with «medjay -p» to kill processes and launch load")
            elif cmd == "matar":
                self.matar(t, o.get("proc"))
            else:
                self.cargar(t, int(o.get("s", 20)))

    def matar(self, t, nombre):
        p = self.procs.get(nombre)
        if not p or not p["vivo"]:
            self.ev(t, "estacion", "Test: cannot kill «%s»: not running" % NOMBRE.get(nombre, nombre))
            return
        self.ev(t, "estacion", "Test: SIGKILL to «%s» (pid %d)" % (NOMBRE.get(nombre, nombre), p["pid"]))
        p["vivo"], p["vuelve"] = 0, time.monotonic() + 0.4

    def cargar(self, t, s):
        if time.monotonic() < self.carga_fin:
            self.ev(t, "estacion", "Test: the load is already running")
            return
        s = max(1, min(60, s))
        self.ev(t, "estacion", "Test: saturates the CPU for %d s with «carga»" % s)
        self.carga_s = s
        self.carga_fin = self.apagado_hasta = time.monotonic() + s

    # ---- un paso de 50 ms ----
    def paso(self):
        ahora = time.monotonic()
        if ahora < self.apagado_hasta:        # la carga se lo come todo menos el lazo de tiempo real
            if self.tiempo_real:
                self.ciclos += 1
            return
        if self.carga_s:                      # acaba de terminar la carga
            t = self.tsim()
            s = self.carga_s
            self.carga_s = 0
            self.ev(t, "estacion", "Test: load finished")
            if self.tiempo_real:
                self.tq_ventana(t, 1053, 7279)
            else:
                self.perdidos += 1
                self.tq_ventana(t, s * 1e6 / 2, s * 1e6 - 17000)
        t = self.tsim()
        self.ordenes()
        self.revivir(t)
        self.mision(t)
        if ahora - self.ult["sis"] >= 1.0:
            self.ult["sis"] = ahora
            self.linea({"k": "sis", "t": round(t, 1), "pruebas": int(self.pruebas), "ham": 1,
                        "carga": int(ahora < self.carga_fin),
                        "p": [{"n": n, "pid": p["pid"], "a": p["a"], "vivo": p["vivo"]} for n, p in self.procs.items()]})
        if self.tq_activo and self.procs["torniquete"]["vivo"]:
            self.ciclos += 1                  # el lazo va a 50 Hz; aquí, a 20 por paso real cuenta 2,5
            if ahora - self.ult["tq"] >= 0.5:
                self.ult["tq"] = ahora
                self.tq_ventana(t, random.uniform(1020, 1090), random.choice([1130, 1160, 1240, 1380, 2375, 1110]))

    def revivir(self, t):
        for n, p in self.procs.items():
            if not p["vivo"] and time.monotonic() >= p["vuelve"]:
                p["vivo"], p["a"], p["pid"] = 1, p["a"] + 1, p["pid"] + 7
                if n == "torniquete":
                    self.ciclos = 0               # proceso nuevo: sus totales empiezan de cero
                # como estacion.c: lo ve en la tabla de procesos al segundo siguiente
                self.ev(t + self.vel, "estacion", "«%s» is back up (start %d, pid %d) · restarted by HAM"
                        % (NOMBRE.get(n, n), p["a"], p["pid"]))

    def tq_ventana(self, t, media, maximo):
        ciclos = int(self.ciclos * 2.5)
        self.linea({"k": "tq", "t": round(t, 1), "p": round(self.p, 1), "obj": self.obj, "alarma": self.alarma,
                    "rt": int(self.tiempo_real), "rm": round(media), "rx": round(maximo), "cic": ciclos, "pd": self.perdidos})

    def mision(self, t):
        ahora = time.monotonic()
        while self.guion and t >= self.guion[0][0]:
            _, f = self.guion.pop(0)
            self.fase = f
            self.linea({"k": "estado", "t": round(t, 1), "fase": f, "nombre": FASES[f], "km": 0, "alt": 0, "wh": 0, "w": 0,
                        "caso": CASO})
            self.ev(t, "mision", "Phase: " + FASES[f])
            if f in (11, 12):
                self.guion = []
        f = self.fase
        if not self.aviso and t >= 20:
            self.aviso = True
            self.linea({"k": "aviso", "t": round(t, 1), "soldado": 17, "lat": HERIDO[0], "lon": HERIDO[1], "grav": 214, "motivo": 1})
            self.ev(t, "aviso", "Valid alert from soldier 17: bleeding, severity 214/255")
        # constantes: empeoran hasta el torniquete y luego se sostienen
        if ahora - self.ult["vit"] >= 1.0 and t >= 5:
            self.ult["vit"] = ahora
            g = mezcla(0, 1, (t - 20) / 800) if not self.tq_activo else 1.0
            fc = mezcla(118, 142, g) + random.uniform(-2, 2)
            pas = mezcla(96, 78, g) + random.uniform(-1.5, 1.5)
            self.linea({"k": "vit", "t": round(t, 1), "fc": round(fc), "pas": round(pas), "spo2": round(mezcla(97, 94, g)),
                        "fr": round(mezcla(18, 26, g)), "temp": round(mezcla(34.2, 32.9, g), 1),
                        "irc": round(mezcla(0.62, 0.24, g), 2), "fiable": int(pas >= 85), "tq": int(self.tq_activo)})
        # vuelo
        if 2 <= f <= 10 and ahora - self.ult["tel"] >= 0.5:
            self.ult["tel"] = ahora
            ida = mezcla(0, 1, (t - 100) / 600)
            vuelta = mezcla(0, 1, (t - 900) / 600)
            k = ida - vuelta if f < 11 else 0
            lat, lon = mezcla(BASE[0], HERIDO[0], k), mezcla(BASE[1], HERIDO[1], k)
            alt = 120 if f in (3, 4, 8, 9) else (20 if f in (5, 6, 7) else mezcla(0, 40, (t - 50) / 30))
            wh = UTIL_WH - (t - 50) * 0.93
            w = 4800 if f in (2, 5, 6, 7, 10) else 1400
            self.linea({"k": "tel", "t": round(t, 1), "lat": round(lat, 6), "lon": round(lon, 6), "alt": round(alt, 1),
                        "v": 33.3 if f in (4, 9) else 0, "wh": round(wh), "w": w,
                        "modo": 3 if f in (4, 9) else (2 if f in (3, 8) else 1), "armado": 1})
        if ahora - self.ult["nav"] >= 2 and f >= 2:
            self.ult["nav"] = ahora
            self.linea({"k": "nav", "t": round(t, 1), "fuente": 0, "sospechoso": 0, "inc": 4, "disc": 3})
            self.linea({"k": "enlace", "t": round(t, 1), "ok": 1, "cola": 0, "caido": 0, "lora_ms": 56.6})
        # últimos metros
        if f >= 5 and not self.respuesta and t >= 715:
            self.respuesta = True
            self.linea({"k": "pregunta", "t": round(t, 1), "texto": "Where is the wound? Say: leg, arm, groin or torso."})
            self.linea({"k": "respuesta", "t": round(t + 4, 1), "zona": 1, "quien": 2})
            self.ev(t, "ia", "The buddy says the wound is in the leg")
        if f >= 5 and not self.loc and t >= 725:
            self.loc = True
            self.linea({"k": "loc", "t": round(t, 1), "resultado": 1, "lat": HERIDO[0] + 0.00002, "lon": HERIDO[1], "error": 3})
            self.linea({"k": "lidar", "t": round(t, 1), "agl": 20.0, "agl_ok": 1, "hueco": 1, "aparte": 0, "emision": 6})
            self.ev(t, "buscador", "UWB beacon verified: soldier 17 at 3 m")
        if f >= 5 and not self.kit and t >= 735:
            self.kit = True
            self.linea({"k": "kit", "t": round(t, 1), "kit": "M1 M2 M3 M4 C7 H8", "urgencia": 1,
                        "motivo": "bleeding; shock; leg; HR 142, SBP 78, SpO2 94%"})
            self.ev(t, "ia", "Kit for this casualty: M1 M2 M3 M4 C7 H8 (urgency immediate)")
        if f == 7 and self.cofre_t is None:
            self.cofre_t = t
        if self.cofre_t is not None and not self.entregado and ahora - self.ult["cofre"] >= 0.5:
            self.ult["cofre"] = ahora
            cable = min(20.0, (t - self.cofre_t) * 0.5)
            fin = cable >= 20.0
            self.linea({"k": "cofre", "t": round(t, 1), "estado": 3 if fin else 1, "entregado": int(fin), "cable": round(cable, 1),
                        "tension": 0 if fin else 23, "temp": 17.8, "alarma_temp": 0})
            if fin:
                self.entregado = True
                self.linea({"k": "en_suelo", "t": round(t, 1)})
                self.ev(t, "cofre", "Kitbox on the ground next to the casualty; reeling in the cable")
        # el compañero pone el manguito 60 s de misión después
        if self.entregado and not self.tq_activo and t >= self.cofre_t + 100:
            self.tq_activo, self.tq_t0, self.obj = True, ahora, 229.0
            self.linea({"k": "torniquete", "t": round(t, 1), "inflar": 1, "obj": 229})
            self.ev(t, "torniquete", "Cuff fitted: inflating to 229 mmHg")
        if self.tq_activo and self.procs["torniquete"]["vivo"]:
            objetivo = self.obj
            paso = 30 * 0.05 if objetivo > self.p else 12 * 0.05
            self.p = min(objetivo, self.p + paso) if objetivo > self.p else max(objetivo, self.p - paso)
            if objetivo and abs(self.p - objetivo) < 2:
                self.p = objetivo + random.uniform(-3, 3)
            self.alarma = 1 if (objetivo and self.p < 195 and ahora - self.tq_t0 > 8) else 0


def main():
    ap = argparse.ArgumentParser(description="Simulated drone for the MedJay ground station")
    ap.add_argument("--puerto", type=int, default=5556)
    ap.add_argument("--velocidad", type=float, default=20)
    ap.add_argument("--sin-tiempo-real", action="store_true", help="like «medjay -n»")
    ap.add_argument("--sin-pruebas", action="store_true", help="like «medjay» without -p")
    a = ap.parse_args()
    srv = socket.create_server(("127.0.0.1", a.puerto))
    print(f"Simulated drone on 127.0.0.1:{a.puerto}. Start estacion/servidor.py in another terminal.")
    while True:
        c, _ = srv.accept()
        print("Station connected: mission starts")
        d = Dron(c, a.velocidad, not a.sin_tiempo_real, not a.sin_pruebas)
        d.linea({"k": "hola", "caso": CASO, "velocidad": a.velocidad})
        try:
            while True:
                d.paso()
                time.sleep(0.05)
        except SystemExit as e:
            print(e)
        finally:
            c.close()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        pass
