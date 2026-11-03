#!/bin/bash
#SBATCH --job-name=nq-dimensiona
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --exclusive
#SBATCH --time=00:30:00
#SBATCH --output=results/slurm/%x-%j.out
# Descobre qual N deixa T1 entre 30 e 60 s no Atlantica (uma execucao por N).
# Depois: NQ=<N escolhido> nos demais scripts.
source scripts/config.sh
cabecalho
for n in ${NS:-16 17 18 19 20}; do
    srun --nodes=1 --ntasks=1 ./nqueens_seq "$n" -d "$DEPTH" -T dimensiona | grep -E '^(N =|Tempo|RESULT)'
done
