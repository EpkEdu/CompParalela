#!/bin/bash
#SBATCH --job-name=nq-gran
#SBATCH --nodes=2
#SBATCH --exclusive
#SBATCH --time=02:00:00
#SBATCH --output=results/slurm/%x-%j.out
# Granularidade e balanceamento com GP processos (default 32), sempre com -v
# (estatistica por escravo e ocupacao do mestre).
#  (a) ping-pong com mensagens do tamanho do protocolo, para cada G;
#  (b1) varia G (tarefas por mensagem) com a profundidade fixa;
#  (b2) varia a profundidade (tamanho da tarefa) com G fixo.
# Rode este ANTES de 02/03: ele e quem justifica o G e o DEPTH escolhidos.
source scripts/config.sh
cabecalho

GS=${GS:-"1 2 4 8 16 64 256 1024"}
DS=${DS:-"2 3 4 5 6"}
GLIST=$(echo $GS $G | tr ' ' '\n' | sort -nu | tr '\n' ' ')
DLIST=$(echo $DS $DEPTH | tr ' ' '\n' | sort -nu | tr '\n' ' ')

echo "### (a) ping-pong"
for g in $GLIST; do
    run_mpi "$GP" ./pingpong -g "$g" -i 5000 -T pingpong
done

echo "### (b1) varia G (tarefas por mensagem), DEPTH=$DEPTH"
for g in $GLIST; do
    for rep in $(seq 1 "$NREP"); do
        echo "### gran g=$g rep=$rep"
        run_mpi "$GP" ./nqueens_mpi "$NQ" -d "$DEPTH" -g "$g" -r 1 -v -T gran
    done
done

echo "### (b2) varia a profundidade, G=$G"
for d in $DLIST; do
    for rep in $(seq 1 "$NREP"); do
        echo "### prof d=$d rep=$rep"
        run_mpi "$GP" ./nqueens_mpi "$NQ" -d "$d" -g "$G" -r 1 -v -T prof
    done
done
