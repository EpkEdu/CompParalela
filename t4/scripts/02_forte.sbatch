#!/bin/bash
#SBATCH --job-name=bf-forte
#SBATCH --nodes=4
#SBATCH --exclusive
#SBATCH --time=02:00:00
#SBATCH --output=results/slurm/%x-%j.out
# Escalabilidade forte: mesma grade, P = 1 2 4 8 16 32 64, NREP repeticoes, verificacao
# por MPI_Allreduce. Cada execucao imprime HOSTS, TIME, PHASES e RESULT.
# Submeta com 4 nos:  sbatch --nodelist=atlantica[01,03,05,06] scripts/02_forte.sbatch
source scripts/config.sh
cabecalho
for P in $PROCS; do
    for rep in $(seq 1 "$NREP"); do
        echo "### forte P=$P rep=$rep"
        run_mpi "$P" ./bf_mpi $ARGS -c allreduce -v
    done
done
