#!/bin/bash
#SBATCH --job-name=bf-dim
#SBATCH --nodes=1
#SBATCH --exclusive
#SBATCH --time=00:30:00
#SBATCH --output=results/slurm/%x-%j.out
# Escolha de N: roda a SEQUENCIAL uma vez para cada N da lista e mostra o tempo.
# Escolha o menor N com tempo entre 30 e 60 s e use-o em todos os demais scripts (N=...).
# Depois confere se o MPI com 8 processos reproduz a sequencial (iters, sum, poscheck).
source scripts/config.sh
cabecalho
for n in ${NLIST:-1536 2048 2560 3072}; do
    echo "### dimensiona N=$n"
    srun --nodes=1 --ntasks=1 ./bf_seq -R "$n" -C "$n" -W "$WMAX" -s "$SEED"
done
echo "### conferencia MPI P=8 x sequencial (N=512)"
srun --nodes=1 --ntasks=1 ./bf_seq -R 512 -C 512 -W "$WMAX" -s "$SEED" | grep RESULT
run_mpi 8 ./bf_mpi -R 512 -C 512 -W "$WMAX" -s "$SEED" | grep -E 'HOSTS|RESULT'
