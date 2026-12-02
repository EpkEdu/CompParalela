# T4 - Fases paralelas com MPI: Bellman-Ford em grade

Caminhos minimos de (0,0) a todas as celulas de uma grade N x N com custo inteiro
1..W por celula (4 vizinhos), por Bellman-Ford sincrono. Para quando nenhuma
distancia mudou (o numero de iteracoes depende dos pesos).

| Arquivo | Conteudo |
|--|--|
| `bf.h` | nucleo comum: pesos por posicao (hash), `relax_row`, resumo do resultado |
| `serial.c` | versao sequencial (referencia de tempo, de `s` e de equivalencia) |
| `fases_bf.c` | versao MPI: fase 1 computacao, fase 2 verificacao (`MPI_Allreduce` ou P `MPI_Bcast`), fase 3 troca (`MPI_Sendrecv`) |
| `scripts/` | `config.sh` + sbatch: 00 dimensiona, 01 serial, 02 forte, 03 coletiva, 04 HT |
| `analisa.py` | tabelas (`results/tabelas.md`) e graficos (`speedup.png`, `fases.png`) |

## Compilar (no cluster)
    make            # gcc/mpicc -O3 -Wall -Wextra -std=gnu11 (mesmas flags nas duas versoes)
    make info       # versoes e CPU, para o relatorio

## Rodar (da raiz do repositorio)
    sbatch scripts/00_dimensiona.sbatch               # escolher N: serial entre 30 e 60 s
    export N=2048 SRUN_EXTRA="--mpi=pmix"             # ou: N=... SRUN_EXTRA=... antes de cada sbatch
    sbatch --export=ALL scripts/01_serial.sbatch      # 10 execucoes (T1, s)
    sbatch --export=ALL --nodelist=atlantica[01,03,05,06] scripts/02_forte.sbatch   # P=1..64
    sbatch --export=ALL --nodelist=atlantica[01,03,05,06] scripts/03_coletiva.sbatch
    sbatch --export=ALL --nodelist=atlantica[01,03,05,06] scripts/04_ht.sbatch
    python3 analisa.py results/slurm                  # le os .out e gera tabelas e graficos

Colocacao: P<=8 em 1 no; P=16 em 2; P=32 em 4 (8/no, sem HT); P=64 em 4 (16/no, HT).
Cada processo executa `./bf_mpi -R N -C N -W 9 -s 12345 -c allreduce` e imprime `HOSTS`, `TIME`,
`PHASES` (media/min/max por fase) e `RESULT` (iters, soma, max, poscheck).

## Equivalencia
`RESULT` da MPI = `RESULT` da sequencial em `iters`, `sum`, `maxd` e `poscheck` (soma ponderada
pela posicao). Validado tambem contra Dijkstra independente e contra a varredura completa (`bf_seq -F`).
