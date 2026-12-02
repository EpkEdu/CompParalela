# Mesmas flags de otimizacao para a sequencial e a paralela (enunciado, secao 5).
# Compile NO CLUSTER; para registrar no relatorio: make info
CC     ?= gcc
MPICC  ?= mpicc
OPT    ?= -O3
CFLAGS ?= $(OPT) -Wall -Wextra -std=gnu11

all: bf_seq bf_mpi dirs

bf_seq: serial.c bf.h
	$(CC) $(CFLAGS) -o $@ serial.c

bf_mpi: fases_bf.c bf.h
	$(MPICC) $(CFLAGS) -o $@ fases_bf.c

info:
	@echo "CC     = $$($(CC) --version | head -1)"
	@echo "MPICC  = $$($(MPICC) --version 2>&1 | head -1)"
	@echo "CFLAGS = $(CFLAGS)"
	@lscpu | egrep 'Model name|Socket|Core|Thread|^CPU\(s\)'

dirs:
	@mkdir -p results/slurm

clean:
	rm -f bf_seq bf_mpi

.PHONY: all info clean dirs
