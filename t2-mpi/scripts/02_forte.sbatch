#!/bin/bash
#SBATCH --job-name=nq-forte
#SBATCH --nodes=2
#SBATCH --exclusive
#SBATCH --time=02:00:00
#SBATCH --output=results/slurm/%x-%j.out
# Escalabilidade FORTE: entrada de referencia fixa (-r 1), P = 2 4 8 16 32 64,
# NREP repeticoes. O mestre conta em P. Processos: P/2 por no (ver run_mpi).
source scripts/config.sh
cabecalho
for P in $PROCS; do
    for rep in $(seq 1 "$NREP"); do
        echo "### forte P=$P rep=$rep"
        run_mpi "$P" ./nqueens_mpi "$NQ" -d "$DEPTH" -g "$G" -r 1 -T forte
    done
done
