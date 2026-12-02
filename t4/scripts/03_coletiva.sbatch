#!/bin/bash
#SBATCH --job-name=bf-coletiva
#SBATCH --nodes=4
#SBATCH --exclusive
#SBATCH --time=01:30:00
#SBATCH --output=results/slurm/%x-%j.out
# Custo da coletiva da verificacao: MPI_Allreduce (um) x P MPI_Bcast (um por processo).
# Mesmo N, mesmas colocacoes; so muda -c. (O Allreduce de 02_forte e o outro lado.)
source scripts/config.sh
cabecalho
for P in ${PROCS_COLETIVA:-"2 8 16 32 64"}; do
    for c in allreduce bcast; do
        for rep in $(seq 1 "$NREP"); do
            echo "### coletiva P=$P c=$c rep=$rep"
            run_mpi "$P" ./bf_mpi $ARGS -c "$c"
        done
    done
done
