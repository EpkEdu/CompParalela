#!/bin/bash
# Versão original com 63 a 1023 processos (mais que as 32 threads de hardware),
# com espera ativa (yield=0) e cedendo o núcleo na espera (yield=1).
# --overcommit libera o Slurm para pôr mais processos que CPUs.
#SBATCH --job-name=escalonador
#SBATCH --partition=LAD_geral
#SBATCH --nodes=2
#SBATCH --nodelist=atlantica[15-16]
#SBATCH --exclusive
#SBATCH --time=02:00:00
#SBATCH --output=%x-%j.out

N=200000
REPS=10
cd "$SLURM_SUBMIT_DIR"

for Y in 0 1; do
    export OMPI_MCA_mpi_yield_when_idle=$Y
    for P in 63 127 255 511 1023; do
        DELTA=$(( (2 * N + P) / (P + 1) ))      # ceil(2n / (P+1))
        echo "== OMPI_MCA_mpi_yield_when_idle=$Y P=$P delta=$DELTA, processos por nó:"
        srun --ntasks=$P --overcommit --distribution=cyclic hostname | sort | uniq -c
        for rep in $(seq $REPS); do
            srun --ntasks=$P --overcommit --distribution=cyclic ./paralelo $N $DELTA
        done
    done
done
