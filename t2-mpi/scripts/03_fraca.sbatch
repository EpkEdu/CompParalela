#!/bin/bash
#SBATCH --job-name=nq-fraca
#SBATCH --nodes=2
#SBATCH --exclusive
#SBATCH --time=04:00:00
#SBATCH --output=results/slurm/%x-%j.out
# Escalabilidade FRACA: com P processos o saco tem P replicas do tabuleiro
# (-r P): o numero de tarefas cresce na proporcao de P e cada tarefa continua
# com o mesmo custo (as replicas sao copias das mesmas subarvores). A linha
# RESULT traz ntasks, que analisa.py divide pelo ntasks da referencia para
# mostrar que o trabalho cresceu P vezes.
source scripts/config.sh
cabecalho
for P in $PROCS; do
    for rep in $(seq 1 "$NREP"); do
        echo "### fraca P=$P rep=$rep"
        run_mpi "$P" ./nqueens_mpi "$NQ" -d "$DEPTH" -g "$G" -r "$P" -T fraca
    done
done
