#!/bin/bash
#SBATCH --job-name=bf-ht
#SBATCH --nodes=4
#SBATCH --exclusive
#SBATCH --time=01:30:00
#SBATCH --output=results/slurm/%x-%j.out
# Efeito do HT isolado: MESMO P, com e sem HT.
#   P=16: 1 no (16 proc = 2/nucleo, HT)  x 2 nos (8/no, sem HT)
#   P=32: 2 nos (16/no, HT)              x 4 nos (8/no, sem HT)
source scripts/config.sh
cabecalho
for cfg in "16 1" "16 2" "32 2" "32 4"; do
    set -- $cfg
    for rep in $(seq 1 "$NREP"); do
        echo "### ht P=$1 nos=$2 rep=$rep"
        run_mpi_n "$1" "$2" ./bf_mpi $ARGS -c allreduce
    done
done
