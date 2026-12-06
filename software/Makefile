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

PIEZAS_COMUNES = src/sha256.c src/claves.c src/evento.c src/mundo.c src/casos.c src/aviso.c src/monitor.c                  src/triaje.c src/vuelo.c src/piloto.c src/mavlink.c src/torniquete.c src/mision.c                  src/navegacion.c src/enlace.c src/buscador.c src/cofre.c src/ia.c src/registro.c src/escena.c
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
PROCESOS = medjay manguito pixhawk registro torniquete vuelo radio ia navegacion buscador cofre aviso mision estacion monitor escena carga

ifeq ($(QNX),1)
HAM ?= 1
ifeq ($(HAM),1)
  LDHAM = -DCON_HAM -lham
endif

BIN_QNX = bin/qnx/$(ARCH)

procesos: $(PROCESOS:%=$(BIN_QNX)/%)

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
	$(CC) $(CFLAGS) -Iqnx -o $@ $< $(PIEZAS_QNX_O) $(LDLIBS) $(if $(filter medjay,$*),$(LDHAM))
# Imagen de arranque de QNX con todos los procesos dentro (qnx/imagen/medjay.build)
imagen: procesos qnx/imagen/medjay.build
	mkifs qnx/imagen/medjay.build $(BIN_QNX)/medjay.ifs

# Arranca la imagen en QEMU con la consola en este terminal (ver qnx/imagen/qemu.py)
qemu: imagen
	python qnx/imagen/qemu.py -i $(BIN_QNX)/medjay.ifs
else
procesos imagen qemu:
	@echo "Esto es para QNX: make QNX=1 $@ (con el SDP 8.0 cargado)"
endif

clean:
	rm -rf bin obj out

.PHONY: all prueba sim procesos imagen qemu clean
