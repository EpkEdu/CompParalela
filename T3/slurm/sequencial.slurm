#!/bin/bash
# Referências sequenciais em um nó exclusivo (um dos dois nós das versões MPI).
#   T1        : Bubble Sort do vetor inteiro
#   T1 delta  : árvore da versão original, para cada delta = ceil(2n/(P+1))
#   T1 -p P   : árvore da versão balanceada com P processos
#SBATCH --job-name=sequencial
#SBATCH --partition=LAD_geral
#SBATCH --nodes=1
#SBATCH --nodelist=atlantica15
#SBATCH --exclusive
#SBATCH --time=01:00:00
#SBATCH --output=%x-%j.out

N=200000
REPS=10
cd "$SLURM_SUBMIT_DIR"
hostname
lscpu

for rep in $(seq $REPS); do ./sequencial $N; done
for P in 3 7 15 31 63 127 255 511 1023; do
    DELTA=$(( (2 * N + P) / (P + 1) ))          # ceil(2n / (P+1))
    for rep in $(seq $REPS); do ./sequencial $N $DELTA; done
done
for P in 2 4 8 16 32 31; do
    for rep in $(seq $REPS); do ./sequencial $N -p $P; done
done
