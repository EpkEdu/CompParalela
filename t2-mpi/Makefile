# Mesmas flags de otimizacao para a sequencial e a paralela (enunciado, 4.2).
# Compile NO CLUSTER; para registrar no relatorio: make info
CC     ?= gcc
MPICC  ?= mpicc
OPT    ?= -O3
CFLAGS ?= $(OPT) -Wall -Wextra -std=gnu11

all: nqueens_seq nqueens_mpi pingpong dirs

nqueens_seq: serial.c nqueens.h
	$(CC) $(CFLAGS) -o $@ serial.c

nqueens_mpi: mestre_escravo.c nqueens.h
	$(MPICC) $(CFLAGS) -o $@ mestre_escravo.c

pingpong: pingpong.c
	$(MPICC) $(CFLAGS) -o $@ pingpong.c

info:
	@echo "CC     = $$($(CC) --version | head -1)"
	@echo "MPICC  = $$($(MPICC) --version 2>&1 | head -1)"
	@echo "CFLAGS = $(CFLAGS)"
	@lscpu | egrep 'Model name|Socket|Core|Thread|^CPU\(s\)'

clean:
	rm -f nqueens_seq nqueens_mpi pingpong

.PHONY: all info clean

dirs:
	@mkdir -p results/slurm

.PHONY: dirs
