#!/bin/bash
#SBATCH --job-name=nq-serial
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --exclusive
#SBATCH --time=01:30:00
#SBATCH --output=results/slurm/%x-%j.out
# T1: NREP execucoes da melhor versao sequencial (sem MPI) em UM no do cluster.
# Use um dos 2 nos das demais medicoes (ex.: --nodelist=<no1>).
# A ultima execucao usa -v (tempo por tarefa, para a razao computacao/comunicacao);
# ela vem marcada timed=1 e analisa.py nao a usa como T1.
source scripts/config.sh
cabecalho
for rep in $(seq 1 "$NREP"); do
    echo "### serial rep=$rep"
    srun --nodes=1 --ntasks=1 ./nqueens_seq "$NQ" -d "$DEPTH" -r "RREF" -T serial
done

echo "### serial com tempo por tarefa"
srun --nodes=1 --ntasks=1 ./nqueens_seq "$NQ" -d "$DEPTH" -r 1 -T serial_ref
srun --nodes=1 --ntasks=1 ./nqueens_seq "$NQ" -d "$DEPTH" -T serial_v -v
