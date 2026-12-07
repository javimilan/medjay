#!/usr/bin/env python3
"""qemu.py: arranca la imagen de QNX en QEMU y le habla por la consola serie.

    python qnx/imagen/qemu.py                         # consola interactiva (Ctrl+] para salir)
    python qnx/imagen/qemu.py -c "medjay" -c "pidin"   # ejecuta comandos y sale
    python qnx/imagen/qemu.py -c "medjay" -t 400 -o out/qnx.log

Se ejecuta desde software/. Busca QEMU en el PATH o en C:/msys64/ucrt64/bin.
La consola de QNX sale por un puerto TCP local (127.0.0.1:5555) y la segunda
serie (/dev/ser2, la del enlace con la estación de tierra) por 127.0.0.1:5556.
Sin virtualización en la BIOS, QEMU emula la CPU (TCG): va más lento, pero QNX
funciona igual. Las cifras de tiempo real solo valen con KVM/WHPX o hardware.
"""
import argparse
import os
import shutil
import socket
import subprocess
import sys
import threading
import time

PROMPT = b"# "


def buscar_qemu():
    q = shutil.which("qemu-system-x86_64")
    if q:
        return q
    for c in ("C:/msys64/ucrt64/bin/qemu-system-x86_64.exe", "C:/Program Files/qemu/qemu-system-x86_64.exe"):
        if os.path.exists(c):
            return c
    sys.exit("No encuentro qemu-system-x86_64 (instálalo con MSYS2: pacman -S mingw-w64-ucrt-x86_64-qemu)")


def conectar(puerto, segundos=20):
    fin = time.time() + segundos
    while time.time() < fin:
        try:
            return socket.create_connection(("127.0.0.1", puerto), timeout=2)
        except OSError:
            time.sleep(0.2)
    sys.exit(f"QEMU no abre el puerto {puerto}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-i", "--imagen", default="bin/qnx/x86_64/medjay.ifs")
    ap.add_argument("-c", "--comando", action="append", default=[], help="comando a ejecutar (se puede repetir)")
    ap.add_argument("-t", "--tiempo", type=float, default=600, help="segundos máximos por comando")
    ap.add_argument("-o", "--salida", help="guarda todo lo que sale por la consola")
    ap.add_argument("--cpus", default="2")
    ap.add_argument("--ram", default="1G")
    ap.add_argument("--puerto", type=int, default=5555)
    ap.add_argument("--acel", default="tcg",
                    help="tcg (CPU emulada, vale en cualquier PC), whpx (Windows con la Plataforma del hipervisor) "
                         "o kvm (Linux). Las cifras de tiempo real solo valen con whpx o kvm")
    a = ap.parse_args()

    qemu = buscar_qemu()
    # WHPX: con la CPU por defecto QNX no arranca; con «max» sí (y la imagen
    # necesita las frecuencias a mano, ver make QNX=1 imagen-whpx).
    acel = ["-accel", a.acel] + (["-cpu", "host"] if a.acel.startswith("kvm") else ["-cpu", "max"])
    args = [qemu, "-kernel", a.imagen, "-m", a.ram, "-smp", a.cpus, *acel,
            "-display", "none", "-no-reboot",
            "-serial", f"tcp:127.0.0.1:{a.puerto},server=on,wait=on",
            "-serial", f"tcp:127.0.0.1:{a.puerto + 1},server=on,wait=off"]
    errores = open((a.salida or "qemu") + ".errores", "wb")      # lo que diga QEMU por su cuenta
    proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=errores)
    s = conectar(a.puerto)
    s.settimeout(0.2)
    log = open(a.salida, "wb") if a.salida else None
    buf = bytearray()

    def leer(hasta, limite):
        """Lee y enseña lo que sale hasta ver `hasta` al final, o hasta el límite."""
        fin = time.time() + limite
        visto = None        # cuándo pareció llegar el prompt
        while time.time() < fin:
            if proc.poll() is not None:
                return False
            try:
                d = s.recv(4096)
            except socket.timeout:
                # Un «#» al final también puede ser un comentario de lo que
                # imprime el comando (una política de secpol, por ejemplo):
                # solo es el prompt si después no llega nada en medio segundo.
                if visto is not None and time.time() - visto > 0.5:
                    buf.clear()
                    return True
                continue
            if not d:
                return False
            sys.stdout.buffer.write(d)
            sys.stdout.flush()
            if log:
                log.write(d)
                log.flush()
            buf.extend(d)
            if hasta and buf.rstrip(b"\r\n").endswith(hasta.rstrip()):
                visto = time.time()
            elif b"\n" in d:            # siguió saliendo texto: no era el prompt
                visto = None
        return False

    try:
        if not leer(PROMPT, 180):
            print("\n[qemu.py] QNX no ha llegado al prompt en 180 s", file=sys.stderr)
            return 1
        if not a.comando:                       # modo interactivo
            print("\n[qemu.py] Consola de QNX. Ctrl+] para salir.", file=sys.stderr)
            parar = threading.Event()

            def eco():
                while not parar.is_set():
                    leer(None, 0.5)
            threading.Thread(target=eco, daemon=True).start()
            for linea in sys.stdin:
                if "\x1d" in linea:
                    break
                s.sendall(linea.replace("\n", "\r").encode())
            parar.set()
            return 0
        for c in a.comando:
            s.sendall(c.encode() + b"\r")
            if not leer(PROMPT, a.tiempo):
                print(f"\n[qemu.py] «{c}» no ha terminado en {a.tiempo:.0f} s", file=sys.stderr)
                return 1
        return 0
    finally:
        try:
            s.close()
        finally:
            proc.terminate()
            try:
                proc.wait(5)
            except subprocess.TimeoutExpired:
                proc.kill()
            if log:
                log.close()


if __name__ == "__main__":
    sys.exit(main())
