#!/bin/bash
# config.sh - parametros e funcao de lancamento comuns a todos os sbatch.
# Os scripts fazem "source scripts/config.sh"; submeta SEMPRE da raiz do repo.
# Qualquer variavel abaixo pode ser sobrescrita no envio, sem editar o arquivo:
#   N=2560 SRUN_EXTRA="--mpi=pmix" sbatch --nodelist=atlantica[01,03,05,06] scripts/02_forte.sbatch

cd "${SLURM_SUBMIT_DIR:-.}" || exit 1

# module load gcc openmpi        # <- ajuste ao cluster, se necessario

N=${N:-2048}          # grade N x N. Escolha com 00_dimensiona (serial entre 30 e 60 s)
WMAX=${WMAX:-9}       # pesos em [1, WMAX]
SEED=${SEED:-12345}   # semente dos pesos (a mesma em todas as execucoes)
NREP=${NREP:-10}      # repeticoes por configuracao (enunciado: 10)
PROCS=${PROCS:-"1 2 4 8 16 32 64"}
SRUN_EXTRA=${SRUN_EXTRA:-}   # ex.: --mpi=pmix

# Nos por numero de processos (enunciado, secao 5: minimo que de 1 processo por nucleo fisico):
#   P <= 8 -> 1 no | P = 16 -> 2 nos | P >= 32 -> 4 nos. O Atlantica tem 8 nucleos fisicos/no
#   (2 sockets x 4) e 16 threads, entao P = 64 (16 por no) usa HT; P <= 32 nao.
nos_para() {
    local P="$1"
    if   [ "$P" -le 8 ];  then echo 1
    elif [ "$P" -le 16 ]; then echo 2
    else echo 4; fi
}

# Lanca P processos em NOS nos, distribuidos igualmente e em blocos.
# Mais de 8 por no => 2 por nucleo fisico (HT), cada um preso a uma thread.
# Uso: run_mpi_n P NOS programa args...      |   run_mpi P programa args... (NOS pela regra)
run_mpi_n() {
    local P="$1" NOS="$2"; shift 2
    local hint=nomultithread bind=cores
    if [ $((P / NOS)) -gt 8 ]; then hint=multithread; bind=threads; fi
    srun $SRUN_EXTRA --nodes="$NOS" --ntasks="$P" --ntasks-per-node=$((P / NOS)) \
         --hint=$hint --cpu-bind=$bind --distribution=block:block "$@"
}
run_mpi() { local P="$1"; shift; run_mpi_n "$P" "$(nos_para "$P")" "$@"; }

ARGS="-R $N -C $N -W $WMAX -s $SEED"

cabecalho() {
    echo "### job=$SLURM_JOB_ID nos=$SLURM_JOB_NODELIST data=$(date -Is)"
    echo "### N=$N WMAX=$WMAX SEED=$SEED NREP=$NREP PROCS='$PROCS'"
    echo "### $(mpicc --version 2>&1 | head -1) | $(grep -m1 '^CFLAGS' Makefile)"
    srun --nodes=1 --ntasks=1 lscpu | grep -E 'Model name|Socket|Core|Thread|^CPU\(s\)' | sed 's/^/### /'
}
