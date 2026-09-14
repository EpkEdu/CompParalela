# Makefile - Trabalho OpenMP: N-Rainhas
#
# Alvos:
#   make            -> compila tudo que existir (seq e, se presente, par)
#   make seq        -> compila so a versao sequencial (nqueens_seq)
#   make par        -> compila so a versao paralela   (nqueens_par)
#   make run-seq N=17     -> compila e roda a sequencial com N=17
#   make run-par N=17 T=4 -> compila e roda a paralela com N=17 e 4 threads
#   make clean      -> remove os binarios gerados
#
# Observacao importante (enunciado, secao 3):
#   As duas versoes usam as MESMAS flags de otimizacao (-O3). A versao
#   paralela e compilada com -fopenmp; a sequencial nao precisa dessa
#   flag, mas isso nao afeta o codigo sequencial em si.

CC      = gcc
CFLAGS  = -O3 -Wall -std=c11
OMPFLAG = -fopenmp

SEQ_SRC = serial.c
PAR_SRC = parallel.c

SEQ_BIN = nqueens_seq
PAR_BIN = nqueens_par

# Numero de rainhas e de threads usados por 'make run-seq' / 'make run-par'
# (podem ser sobrescritos na linha de comando, ex: make run-seq N=16)
N ?= 17
T ?= 4

.PHONY: all seq par clean run-seq run-par

# 'all' compila a sequencial sempre; a paralela so se o arquivo-fonte
# ja existir no diretorio (assim o make nao quebra antes de voces
# criarem nqueens_parallel.c).
all: seq
ifneq (,$(wildcard $(PAR_SRC)))
all: par
endif

seq: $(SEQ_BIN)

par: $(PAR_BIN)

$(SEQ_BIN): $(SEQ_SRC)
	$(CC) $(CFLAGS) -o $@ $<

$(PAR_BIN): $(PAR_SRC)
	$(CC) $(CFLAGS) $(OMPFLAG) -o $@ $<

run-seq: seq
	./$(SEQ_BIN) $(N)

run-par: par
	OMP_NUM_THREADS=$(T) ./$(PAR_BIN) $(N)

clean:
	rm -f $(SEQ_BIN) $(PAR_BIN)