# Mesmas flags de otimização nas três versões.
CFLAGS = -O2

all: sequencial paralelo balanceado

sequencial: sequencial.c
	gcc $(CFLAGS) -o $@ $<

paralelo: paralelo.c
	mpicc $(CFLAGS) -o $@ $<

balanceado: balanceado.c
	mpicc $(CFLAGS) -o $@ $<

clean:
	rm -f sequencial paralelo balanceado
