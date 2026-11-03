# T2 - N-Rainhas mestre/escravo com MPI

Tarefa = subárvore da busca depois de fixar as rainhas das primeiras `depth` linhas (3 máscaras de
64 bits, 24 bytes). O mestre (rank 0) guarda o saco; os escravos pedem trabalho, resolvem com o
mesmo `solve_count` do T1 e devolvem uma contagem (8 bytes) por tarefa.

| Arquivo | Papel |
|---|---|
| `nqueens.h` | kernel `solve_count`, montagem do saco (`enumerate`), tabela de soluções conhecidas, `poscheck` (usado pelas duas versões) |
| `serial.c` | T1: melhor versão sequencial, sem MPI, mesmas tarefas e mesmo kernel |
| `mestre_escravo.c` | versão MPI mestre/escravo (tags `TAG_REQUEST/RESULT/WORK/STOP`) |
| `pingpong.c` | custo de ida e volta de uma mensagem do tamanho do protocolo (rank 0 ↔ cada rank) |
| `scripts/*.sbatch`, `scripts/config.sh` | experimentos no Atlântica |
| `analisa.py` | recalcula tabelas e gráficos a partir das saídas do Slurm |

## Compilar (no cluster, mesmas flags nas duas versões)

```bash
module load ...            # GCC + MPI do Atlântica (ajuste em scripts/config.sh)
make                       # -O3 nas três; 'make info' mostra compilador, flags e lscpu
make OPT="-O3 -march=native"   # se quiser; vale para as duas versões
```

## Teste rápido (qualquer máquina)

```bash
./nqueens_seq 12 -d 3
mpirun -n 4 ./nqueens_mpi 12 -d 3 -g 4 -v      # tem de dar as mesmas soluções e o mesmo poscheck
```

Opções do MPI: `-d` profundidade, `-g` tarefas por mensagem, `-r` réplicas (fraca), `-T` rótulo,
`-v` estatísticas por escravo e ocupação do mestre. A sequencial aceita `-d -r -T -v`.

## Rodar os experimentos

Envie sempre da raiz do repositório, fixando os mesmos 2 nós (`--nodelist` ou `--nodes` conforme a
partição). Variáveis (`NQ`, `DEPTH`, `G`, `NREP`, `PROCS`, `GP`) podem ser passadas no envio.

```bash
make dirs
sbatch --nodelist=NO1 scripts/00_dimensiona.sbatch        # 1. escolha NQ: T1 entre 30 e 60 s
export NQ=<N escolhido>
sbatch --nodelist=NO1 scripts/01_serial.sbatch            # 2. T1 (10 execuções) + tempo por tarefa
sbatch --nodelist=NO1,NO2 scripts/04_granularidade.sbatch # 3. justifica G e DEPTH (P=32, com -v)
export G=<tarefas por mensagem escolhido> DEPTH=<profundidade escolhida>
sbatch --nodelist=NO1,NO2 scripts/02_forte.sbatch         # 4. P = 2 4 8 16 32 64
sbatch --nodelist=NO1,NO2 scripts/03_fraca.sbatch         # 5. mesmos P, trabalho = P x referência
python3 analisa.py results/slurm/*.out                    # 6. tabelas e gráficos
```

Em `scripts/config.sh`, `G` vem provisório (8): defina-o depois do passo 3. Se o MPI do cluster
exigir, use `SRUN_EXTRA="--mpi=pmix"`.

## Convenções de medição

- **Processos por nó**: `run_mpi` coloca P/2 processos em cada um dos 2 nós, em blocos (ranks
  `0..P/2-1` no 1º nó, junto com o mestre; o resto no 2º). Até P=32 vale 1 processo por núcleo físico
  (`--hint=nomultithread`); P=64 usa os 2 threads de hardware de cada núcleo (HT). A linha
  `PLACEMENT` de cada execução registra o que de fato ocorreu.
- **Região medida** (`MPI_Wtime` no mestre): do primeiro envio até a chegada do último resultado.
  Montagem do saco, `MPI_Bcast` dos parâmetros, barreira inicial, verificação e estatísticas ficam
  de fora. A sequencial mede o mesmo trecho (resolver todas as tarefas) com `CLOCK_MONOTONIC`.
- **O mestre conta em P e não calcula**: com P processos só há P-1 escravos, então o teto de
  eficiência é (P-1)/P. `analisa.py` mostra essa coluna.
- **Fraca**: `-r P` cria P cópias do saco (mesmas subárvores, mesmo custo por tarefa). A tabela
  mostra `tarefas / referência = P`.
- **Equivalência**: toda linha `RESULT` traz `solutions` (conferida com o valor conhecido do N, campo
  `known`) e `poscheck`, checksum que depende da posição de cada resultado: se uma contagem voltasse
  para a posição errada, a soma das soluções não mudaria, mas o `poscheck` sim. `analisa.py` compara
  todas as execuções com a sequencial, inclusive a fraca (por fórmula, sem rodar a sequencial P vezes).
- **Saídas brutas**: `results/slurm/*.out` guarda todas as execuções; `analisa.py` só lê esses arquivos.
