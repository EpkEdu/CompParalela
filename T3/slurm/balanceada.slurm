#!/bin/bash
# Versão balanceada com 2, 4, 8, 16, 32 e 31 processos em 2 nós exclusivos.
#SBATCH --job-name=balanceada
#SBATCH --partition=LAD_geral
#SBATCH --nodes=2
#SBATCH --nodelist=atlantica[15-16]
#SBATCH --exclusive
#SBATCH --time=01:00:00
#SBATCH --output=%x-%j.out

N=200000
REPS=10
cd "$SLURM_SUBMIT_DIR"

for P in 2 4 8 16 32 31; do
    echo "== P=$P, processos por nó:"
    srun --ntasks=$P --distribution=cyclic hostname | sort | uniq -c
    for rep in $(seq $REPS); do
        srun --ntasks=$P --distribution=cyclic ./balanceado $N
    done
done
