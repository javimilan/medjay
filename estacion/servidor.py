#!/usr/bin/env python3
"""servidor.py: estación de tierra de MedJay (mando y médico) en el navegador.

    python estacion/servidor.py                 # se conecta a QEMU (127.0.0.1:5556)
    python estacion/servidor.py --serie 127.0.0.1:5556 --puerto 8080
    python estacion/servidor.py --foto estado.json  # un estado guardado, sin QEMU

Se conecta a la segunda línea serie de QNX (/dev/ser2), por la que el proceso
`estacion` saca el estado del dron en JSON, una línea por mensaje, como haría
un módem de telemetría. Abre http://127.0.0.1:8080 para verlo y para mandar
órdenes (vetar el despegue, confirmar el kit, revocar un monitor, autorizar
que se afloje el torniquete). Las órdenes vuelven por la misma línea serie y,
dentro del dron, pasan por su radio: si está inhibida, esperan en cola.

Con `medjay -p` (pruebas) la página enseña además un panel para la demo:
matar un proceso vigilado por HAM y saturar la CPU con `carga`. Esas dos no
son órdenes del mando: las ejecuta el proceso `estacion` dentro de QNX y solo
si medjay se arrancó con -p.

Sin QEMU, `python estacion/simulador.py` hace de dron para probar la página.

Solo biblioteca estándar de Python.
"""
import argparse
import json
import os
import queue
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

AQUI = os.path.dirname(os.path.abspath(__file__))
ORDENES = {"veto", "confirmar", "revocar", "aflojar", "matar", "carga"}
VIGILADOS = {"torniquete", "vuelo", "radio", "ia", "navegacion"}   # los que levanta HAM


class Puente:
    """La línea serie con el dron, el último estado y los clientes conectados."""

    def __init__(self, host, puerto):
        self.host, self.puerto = host, puerto
        self.sock = None
        self.cerrojo = threading.Lock()
        self.ultimo = {}            # último mensaje de cada clase ("estado", "tel", ...)
        self.eventos = []           # los últimos eventos
        self.presion = []           # historia del torniquete
        self.clientes = []
        self.conectado = False

    def guardar(self, m):
        k = m.get("k")
        with self.cerrojo:
            if k == "ev":
                self.eventos = (self.eventos + [m])[-300:]
            elif k == "tq":
                self.presion = (self.presion + [m])[-600:]
                self.ultimo[k] = m
            elif k == "hola":
                self.ultimo, self.eventos, self.presion = {"hola": m}, [], []
            else:
                self.ultimo[k] = m
            clientes = list(self.clientes)
        for c in clientes:
            try:
                c.put_nowait(m)
            except queue.Full:
                pass

    def foto(self):
        with self.cerrojo:
            return {"conectado": self.conectado, "ultimo": dict(self.ultimo),
                    "eventos": list(self.eventos), "presion": list(self.presion)}

    def leer(self):
        while True:
            try:
                s = socket.create_connection((self.host, self.puerto), timeout=3)
            except OSError:
                time.sleep(1)
                continue
            s.settimeout(None)
            self.sock, self.conectado = s, True
            self.guardar({"k": "linea", "ok": True})
            buf = b""
            try:
                while True:
                    d = s.recv(4096)
                    if not d:
                        break
                    buf += d
                    while b"\n" in buf:
                        l, buf = buf.split(b"\n", 1)
                        l = l.strip()
                        if not l.startswith(b"{"):
                            continue
                        try:
                            self.guardar(json.loads(l.decode("utf-8", "replace")))
                        except ValueError:
                            pass
            except OSError:
                pass
            self.sock, self.conectado = None, False
            self.guardar({"k": "linea", "ok": False})
            time.sleep(1)

    def mandar(self, orden):
        s = self.sock
        if not s:
            return False
        try:
            s.sendall((json.dumps(orden) + "\n").encode())
            return True
        except OSError:
            return False


def manejador(puente):
    class M(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def responder(self, codigo, tipo, cuerpo):
            self.send_response(codigo)
            self.send_header("Content-Type", tipo)
            self.send_header("Content-Length", str(len(cuerpo)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(cuerpo)

        def do_GET(self):
            self.path = self.path.split("?", 1)[0]
            if self.path in ("/", "/index.html"):
                with open(os.path.join(AQUI, "index.html"), "rb") as f:
                    self.responder(200, "text/html; charset=utf-8", f.read())
            elif self.path.startswith("/assets/"):
                nombre = os.path.basename(self.path)
                ruta = os.path.join(AQUI, "assets", nombre)
                tipos = {".woff2": "font/woff2", ".svg": "image/svg+xml"}
                tipo = tipos.get(os.path.splitext(nombre)[1])
                if tipo and os.path.isfile(ruta):
                    with open(ruta, "rb") as f:
                        self.responder(200, tipo, f.read())
                else:
                    self.responder(404, "text/plain; charset=utf-8", "No existe".encode())
            elif self.path == "/estado":
                self.responder(200, "application/json", json.dumps(puente.foto()).encode())
            elif self.path == "/flujo":
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                q = queue.Queue(2000)
                with puente.cerrojo:
                    puente.clientes.append(q)
                try:
                    self.wfile.write(b"data: " + json.dumps({"k": "foto", **puente.foto()}).encode() + b"\n\n")
                    self.wfile.flush()
                    while True:
                        try:
                            m = q.get(timeout=15)
                            self.wfile.write(b"data: " + json.dumps(m).encode() + b"\n\n")
                        except queue.Empty:
                            self.wfile.write(b": sigo aqui\n\n")
                        self.wfile.flush()
                except OSError:
                    pass
                finally:
                    with puente.cerrojo:
                        puente.clientes.remove(q)
            else:
                self.responder(404, "text/plain; charset=utf-8", "No existe".encode())

        def do_POST(self):
            if self.path != "/orden":
                return self.responder(404, "text/plain; charset=utf-8", b"")
            n = int(self.headers.get("Content-Length", "0") or 0)
            try:
                orden = json.loads(self.rfile.read(min(n, 1000)) or b"{}")
            except ValueError:
                return self.responder(400, "application/json", b'{"ok":false,"error":"JSON mal formado"}')
            if orden.get("cmd") not in ORDENES:
                return self.responder(400, "application/json", b'{"ok":false,"error":"orden desconocida"}')
            limpia = {"cmd": orden["cmd"]}
            try:
                if orden["cmd"] == "revocar":
                    limpia["soldado"] = int(orden.get("soldado", 17))
                elif orden["cmd"] == "carga":
                    limpia["s"] = max(1, min(60, int(orden.get("s", 20))))
            except (TypeError, ValueError):
                return self.responder(400, "application/json", b'{"ok":false,"error":"numero mal formado"}')
            if orden["cmd"] == "matar":
                if orden.get("proc") not in VIGILADOS:
                    return self.responder(400, "application/json", b'{"ok":false,"error":"solo procesos vigilados por HAM"}')
                limpia["proc"] = orden["proc"]
            ok = puente.mandar(limpia)
            self.responder(200 if ok else 503, "application/json",
                           json.dumps({"ok": ok, "error": None if ok else "sin línea con el dron"}).encode())

    return M


def main():
    ap = argparse.ArgumentParser(description="Estación de tierra de MedJay")
    ap.add_argument("--serie", default="127.0.0.1:5556", help="host:puerto de /dev/ser2 en QEMU")
    ap.add_argument("--puerto", type=int, default=8080)
    ap.add_argument("--foto", help="sirve un estado guardado (JSON de /estado) en vez de conectarse al dron")
    a = ap.parse_args()
    host, puerto = a.serie.rsplit(":", 1)
    puente = Puente(host, int(puerto))
    if a.foto:
        with open(a.foto, encoding="utf-8") as f:
            g = json.load(f)
        puente.ultimo, puente.eventos, puente.presion = g["ultimo"], g["eventos"], g["presion"]
        puente.conectado = g.get("conectado", True)
    else:
        threading.Thread(target=puente.leer, daemon=True).start()
    srv = ThreadingHTTPServer(("127.0.0.1", a.puerto), manejador(puente))
    print(f"Estación de tierra en http://127.0.0.1:{a.puerto}  (línea serie del dron: {a.serie})")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
