#!/bin/bash
#SBATCH --job-name=bf-serial
#SBATCH --nodes=1
#SBATCH --exclusive
#SBATCH --time=01:00:00
#SBATCH --output=results/slurm/%x-%j.out
# Versao sequencial: NREP execucoes. De cada uma sai o tempo total e as parcelas
# (setup, laco, final): s = (setup + final) / total, medido AQUI, alimenta o teto de Amdahl.
source scripts/config.sh
cabecalho
for rep in $(seq 1 "$NREP"); do
    echo "### serial rep=$rep"
    srun --nodes=1 --ntasks=1 ./bf_seq $ARGS
done
