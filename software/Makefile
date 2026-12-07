# Compilar en el PC (Windows con MinGW, Linux o macOS):
#   make            compila bin/sim_mision y bin/pruebas
#   make prueba     compila y pasa las pruebas
#   make sim        compila y ejecuta la simulación (escribe out/datos.js)
# En Windows con WinLibs el programa se llama mingw32-make.
#
# Para QNX 8.0 (con el entorno del SDP cargado: source qnxsdp-env.sh):
#   make QNX=1                 sim_mision y pruebas para QNX (todo en un proceso)
#   make QNX=1 procesos        cada pieza en su proceso, en bin/qnx/x86_64/ (ver qnx/README.md)
#   make QNX=1 ARCH=aarch64le  para ARM de 64 bits (Raspberry Pi 4) en vez de x86_64
#   make QNX=1 HAM=0 procesos  sin HAM (el lanzador reinicia el torniquete él mismo)
#   make QNX=1 imagen          imagen de arranque de QNX con todo dentro (bin/qnx/x86_64/medjay.ifs)
#   make QNX=1 qemu            la arranca en QEMU (consola en el terminal)
#   make QNX=1 imagen-generar  imagen que aprende la política de seguridad (secpolgenerate)
#   make QNX=1 imagen-segura   imagen con la política obligatoria (qnx/imagen/medjay.secpol)

ifeq ($(QNX),1)
  ARCH ?= x86_64
  CC = qcc -Vgcc_nto$(ARCH)
  CFLAGS = -std=gnu11 -O2 -Wall -Wextra -Iinclude -D_QNX_SOURCE
else
  ifeq ($(origin CC),default)
    CC = gcc
  endif
  CFLAGS = -std=c11 -O2 -Wall -Wextra -Iinclude
endif
LDLIBS = -lm

PIEZAS_COMUNES = src/sha256.c src/claves.c src/evento.c src/mundo.c src/casos.c src/aviso.c src/monitor.c                  src/triaje.c src/vuelo.c src/piloto.c src/mavlink.c src/torniquete.c src/mision.c                  src/navegacion.c src/enlace.c src/buscador.c src/cofre.c src/ia.c src/registro.c src/escena.c src/lidar.c
PIEZAS = src/bus.c $(PIEZAS_COMUNES)

# En Windows, ejecutar desde Git Bash (necesita mkdir -p y rm -rf)
ifeq ($(OS)$(QNX),Windows_NT)
  EXE = .exe
else
  EXE =
endif
MKDIR = mkdir -p $(1)

all: bin/sim_mision$(EXE) bin/pruebas$(EXE)

bin/sim_mision$(EXE): $(PIEZAS) src/sim_mision.c include/*.h
	@$(call MKDIR,bin)
	$(CC) $(CFLAGS) -o $@ $(PIEZAS) src/sim_mision.c $(LDLIBS)

bin/pruebas$(EXE): $(PIEZAS) test/pruebas.c include/*.h
	@$(call MKDIR,bin)
	$(CC) $(CFLAGS) -o $@ $(PIEZAS) test/pruebas.c $(LDLIBS)

prueba: bin/pruebas$(EXE)
	@$(call MKDIR,out)
	./bin/pruebas$(EXE)

sim: bin/sim_mision$(EXE)
	@$(call MKDIR,out)
	./bin/sim_mision$(EXE)

# ---- QNX: cada pieza en su proceso ----
# Las mismas piezas que en el PC, pero con bus_qnx.c (MsgSend/MsgReceive) en vez de bus.c.
PIEZAS_QNX = src/bus_qnx.c src/rutas.c $(PIEZAS_COMUNES) qnx/comun.c
PROCESOS = medjay manguito pixhawk lidar registro torniquete vuelo radio ia navegacion buscador cofre aviso mision estacion monitor escena carga
# Herramienta de prueba, no va en la misión: la IA comprometida de la política de seguridad
HERRAMIENTAS = intruso

ifeq ($(QNX),1)
HAM ?= 1
ifeq ($(HAM),1)
  LDHAM = -DCON_HAM -lham
endif

BIN_QNX = bin/qnx/$(ARCH)

procesos: $(PROCESOS:%=$(BIN_QNX)/%) $(HERRAMIENTAS:%=$(BIN_QNX)/%)

# Las piezas se compilan antes a objetos, cada una en su carpeta. Si se pasan
# todas como .c, qcc deja qnx/torniquete.c y src/torniquete.c en el mismo
# torniquete.o temporal, uno pisa al otro y el programa se queda sin main().
OBJ_QNX = obj/qnx/$(ARCH)
PIEZAS_QNX_O = $(PIEZAS_QNX:%.c=$(OBJ_QNX)/%.o)

$(OBJ_QNX)/%.o: %.c include/*.h qnx/*.h
	@$(call MKDIR,$(dir $@))
	$(CC) $(CFLAGS) -Iqnx -c -o $@ $<

$(BIN_QNX)/%: qnx/%.c $(PIEZAS_QNX_O) include/*.h qnx/*.h
	@$(call MKDIR,$(BIN_QNX))
	$(CC) $(CFLAGS) -Iqnx -o $@ $< $(PIEZAS_QNX_O) $(LDLIBS) -lsecpol $(if $(filter medjay,$*),$(LDHAM))
# Imagen de arranque de QNX con todos los procesos dentro (qnx/imagen/medjay.build)
imagen: procesos qnx/imagen/medjay.build
	mkifs qnx/imagen/medjay.build $(BIN_QNX)/medjay.ifs

# Las dos imágenes con secpol salen de medjay.build cambiando solo el guion de
# arranque (y libsecpol en la de aprender): el resto de la imagen es idéntico.
obj/medjay-%.build: qnx/imagen/medjay.build qnx/imagen/arranque-%.build
	@$(call MKDIR,obj)
	sed -e '/^\[+script\] startup-script = {/,/^}/{/^}/r qnx/imagen/arranque-$*.build' -e 'd}' -e '/^libsecpol.so.1$$/d' $< > $@

# La política se compila en el PC. Sin -m: una vez cargada no se puede cambiar.
obj/secpol.bin: qnx/imagen/medjay.secpol
	@$(call MKDIR,obj)
	secpolcompile -o $@ $<

imagen-generar: procesos obj/medjay-generar.build
	mkifs obj/medjay-generar.build $(BIN_QNX)/medjay-generar.ifs

imagen-segura: procesos obj/medjay-segura.build obj/secpol.bin
	mkifs obj/medjay-segura.build $(BIN_QNX)/medjay-segura.ifs

# Imagen para QEMU con WHPX (Windows con la Plataforma del hipervisor). Dentro
# de WHPX el arranque de QNX no consigue medir sus relojes («No system clock»):
# se los damos a mano. FREQ es la frecuencia base de la CPU del PC (la del TSC);
# 3700M es la del Ryzen 5 5600X del sobremesa. Comprobado: un sleep 60 de QNX
# dura 59,99 s en el reloj de Windows.
FREQ ?= 3700M
obj/whpx.build: qnx/imagen/medjay.build
	@$(call MKDIR,obj)
	sed 's/startup-x86 -D8250..115200 -zz/startup-x86 -D8250..115200 -z -f $(FREQ),$(FREQ),1193182H/' $< > $@

imagen-whpx: procesos obj/whpx.build
	mkifs obj/whpx.build $(BIN_QNX)/medjay-whpx.ifs

# Arranca la imagen en QEMU con la consola en este terminal (ver qnx/imagen/qemu.py)
qemu: imagen
	python qnx/imagen/qemu.py -i $(BIN_QNX)/medjay.ifs
else
procesos imagen imagen-generar imagen-segura qemu:
	@echo "Esto es para QNX: make QNX=1 $@ (con el SDP 8.0 cargado)"
endif

clean:
	rm -rf bin obj out

.PHONY: all prueba sim procesos imagen imagen-generar imagen-segura qemu clean
