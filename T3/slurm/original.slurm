#!/bin/bash
# Versão original (Figura 1) com 1, 3, 7, 15 e 31 processos em 2 nós exclusivos.
# Distribuição cíclica: rank r vai para o nó r % 2 (as folhas ficam meio a meio).
#SBATCH --job-name=original
#SBATCH --partition=LAD_geral
#SBATCH --nodes=2
#SBATCH --nodelist=atlantica[15-16]
#SBATCH --exclusive
#SBATCH --time=01:00:00
#SBATCH --output=%x-%j.out

N=200000
REPS=10
cd "$SLURM_SUBMIT_DIR"
srun --ntasks=2 --ntasks-per-node=1 --label lscpu
ompi_info --param mpi all --level 9 | grep yield_when_idle    # valor padrão

for P in 1 3 7 15 31; do
    DELTA=$(( (2 * N + P) / (P + 1) ))          # ceil(2n / (P+1))
    echo "== P=$P delta=$DELTA, processos por nó:"
    srun --ntasks=$P --distribution=cyclic hostname | sort | uniq -c
    for rep in $(seq $REPS); do
        srun --ntasks=$P --distribution=cyclic ./paralelo $N $DELTA
    done
done
