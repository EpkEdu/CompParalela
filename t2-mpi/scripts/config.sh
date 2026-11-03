
#!/bin/bash
# config.sh - parametros e funcao de lancamento comuns a todos os sbatch.
# Os scripts fazem "source scripts/config.sh"; submeta SEMPRE da raiz do repo
# (o Slurm entra em $SLURM_SUBMIT_DIR).
#
# Qualquer variavel abaixo pode ser sobrescrita no momento do envio, sem editar
# o arquivo:   NQ=19 G=8 sbatch --nodelist=atlantica[01-02] scripts/02_forte.sbatch

cd "${SLURM_SUBMIT_DIR:-.}" || exit 1

# --- AJUSTE ao cluster (nome do modulo de MPI/GCC no Atlantica) -------------
# module load gcc openmpi
# ----------------------------------------------------------------------------

NQ=${NQ:-18}          # N do tabuleiro de referencia: escolha com 00_dimensiona (T1 entre 30 e 60 s)
DEPTH=${DEPTH:-4}     # profundidade de corte (tamanho de cada tarefa)
G=${G:-8}             # tarefas por mensagem. PROVISORIO: defina-o depois de rodar 04_granularidade
NREP=${NREP:-10}      # repeticoes por configuracao (enunciado: 10)
RREF=${RREF:-1}
PROCS=${PROCS:-"2 4 8 16 32"}   # 64 = Hyper-Threading (2 processos por nucleo fisico)
GP=${GP:-32}          # processos da analise de granularidade/balanceamento
SRUN_EXTRA=${SRUN_EXTRA:-}         # ex.: --mpi=pmix, se o MPI do cluster exigir

# Lanca P processos distribuidos IGUALMENTE nos 2 nos alocados (P/2 por no),
# em blocos: ranks 0..P/2-1 no 1o no (com o mestre), o resto no 2o no.
# Ate 32 processos: 1 por nucleo fisico (nomultithread). 64: 2 por nucleo (HT).
# Uso: run_mpi P programa args...
run_mpi() {
    local P="$1"
    shift
    local hint="nomultithread"
    local bind="cores"

    if [ "$P" -gt 16 ]; then
        hint="multithread"
        bind="threads"
    fi

    srun $SRUN_EXTRA --nodes=2 --ntasks="$P" --ntasks-per-node="$((P / 2))" \
         --hint="$hint" --cpu-bind="$bind" --distribution=block:block "$@"
}

# Cabecalho que fica registrado na saida do Slurm (reproducao/relatorio).
cabecalho() {
    echo "### job=$SLURM_JOB_ID nos=$SLURM_JOB_NODELIST data=$(date -Is)"
    echo "### NQ=$NQ DEPTH=$DEPTH RREF=$RREF  G=$G NREP=$NREP PROCS='$PROCS' GP=$GP"
    echo "### $(mpicc --version 2>&1 | head -1) | $(grep -m1 '^OPT\|CFLAGS' Makefile)"
    srun --nodes=1 --ntasks=1 lscpu | grep -E 'Model name|Socket|Core|Thread|^CPU\(s\)' | sed 's/^/### /'
}
