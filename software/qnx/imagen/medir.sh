#!/usr/bin/env bash
# medir.sh: mide el retraso del lazo del torniquete en QEMU, con y sin carga,
# con y sin tiempo real. Se ejecuta desde software/, con la imagen ya hecha.
#
#   qnx/imagen/medir.sh whpx      # Windows con la Plataforma del hipervisor (antes: make QNX=1 imagen-whpx)
#   qnx/imagen/medir.sh kvm       # Linux
#   qnx/imagen/medir.sh tcg       # sin aceleración: las cifras no valen
#
# Cada pasada lanza hemorragia40 (torniquete sin incidencias) en segundo plano, espera a que el torniquete
# apriete y entonces satura todas las CPU 20 s con `carga` (SCHED_FIFO,
# prioridad 20). La primera pasada va con SCHED_SPORADIC (prioridad 50); la
# segunda con `medjay -n`, sin tiempo real. El torniquete imprime su retraso
# al despertar cada pocos segundos y un histograma al terminar.
set -euo pipefail
acel="${1:-whpx}"
salida="out/medida-$acel.log"
imagen="bin/qnx/x86_64/medjay.ifs"
[ "$acel" = whpx ] && imagen="bin/qnx/x86_64/medjay-whpx.ifs"   # make QNX=1 imagen-whpx

python qnx/imagen/qemu.py -i "$imagen" --acel "$acel" -t 900 -o "$salida" \
  -c "medjay -x 20 hemorragia40 > /dev/shmem/rt.log 2>&1 &" \
  -c "sleep 80" \
  -c "carga -s 20" \
  -c "wait" \
  -c "grep -E 'Lazo 50 Hz|Retraso al despertar|carga' /dev/shmem/rt.log" \
  -c "medjay -n -x 20 hemorragia40 > /dev/shmem/nort.log 2>&1 &" \
  -c "sleep 80" \
  -c "carga -s 20" \
  -c "wait" \
  -c "grep -E 'Lazo 50 Hz|Retraso al despertar|carga' /dev/shmem/nort.log" \
  > /dev/null

echo "Hecho: $salida"
grep -a -E "^# |Lazo 50 Hz|Retraso al despertar|carga" "$salida" | tr -d '\r'
