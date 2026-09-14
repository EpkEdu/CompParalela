/*
 * nqueens_parallel.c
 *
 * Versao paralela do problema das N-Rainhas, usando OpenMP.
 * Mesma logica de bitmask da versao sequencial (nqueens_sequential.c);
 * a diferenca esta em COMO a arvore de busca e percorrida.
 *
 * Por que "task" e nao "parallel for":
 *   A busca e uma recursao com poda (backtracking). O numero de ramos
 *   sobreviventes a partir de cada rainha na primeira linha varia muito
 *   (poda irregular), entao a carga de trabalho por ramo e HETEROGENEA.
 *   Um "parallel for" simples sobre a primeira linha ja ajudaria, mas
 *   com poucos ramos (no maximo N) para poucas threads, o desbalanceamento
 *   fica visivel. Por isso, geramos tarefas (omp task) ate uma certa
 *   profundidade (task_depth) da arvore, criando BEM mais tarefas do que
 *   threads -- isso permite que o escalonador do runtime distribua o
 *   trabalho de forma mais equilibrada conforme as tarefas terminam.
 *
 * Estrategia:
 *   - Ate "task_depth" niveis de profundidade: cada ramo vira uma nova
 *     tarefa OpenMP (omp task), que e escalonada dinamicamente entre as
 *     threads disponiveis pelo runtime.
 *   - Abaixo de "task_depth": a busca continua sequencialmente dentro da
 *     propria tarefa (evita overhead de criar uma tarefa para cada no da
 *     arvore, que seria caro demais).
 *   - O contador de solucoes de cada tarefa e local (evita contencao);
 *     so ao final de cada tarefa ele e somado ao contador global via
 *     "atomic" (poucas somas, uma por tarefa -- nao uma por solucao).
 *
 * Compilacao (mesma otimizacao -O3 da versao sequencial):
 *   gcc -O3 -Wall -fopenmp -o nqueens_par nqueens_parallel.c
 *
 * Uso:
 *   OMP_NUM_THREADS=4 ./nqueens_par N [task_depth]
 *
 * Exemplo:
 *   OMP_NUM_THREADS=4 ./nqueens_par 17 3
 *
 * Se "task_depth" nao for informado, um valor padrao razoavel e usado.
 */

#define _POSIX_C_SOURCE 199309L

#include <stdio.h>
#include <stdlib.h>
#include <omp.h>

/* Contador global de solucoes. So e atualizado uma vez por TAREFA
 * (nao uma vez por solucao), via atomic, para minimizar contencao. */
static long long solution_count = 0;

/*
 * Busca puramente sequencial a partir de um estado dado, retornando
 * o numero de solucoes encontradas a partir dali. E usada:
 *   (a) dentro de cada tarefa, para continuar a busca sem gerar mais
 *       tarefas (abaixo de task_depth);
 *   (b) como a propria logica da versao sequencial, so que retornando
 *       a contagem em vez de incrementar uma global diretamente
 *       (importante: cada tarefa acumula em variavel local, sem
 *       nenhum estado compartilhado durante a recursao).
 */
static long long solve_count(int n, int row, unsigned long long cols,
                              unsigned long long diagL, unsigned long long diagR,
                              unsigned long long full)
{
    if (row == n) {
        return 1;
    }

    unsigned long long occupied = cols | diagL | diagR;
    unsigned long long available = full & ~occupied;
    long long count = 0;

    while (available) {
        unsigned long long bit = available & (-available);
        available ^= bit;

        count += solve_count(n, row + 1,
                              cols | bit,
                              (diagL | bit) << 1,
                              (diagR | bit) >> 1,
                              full);
    }

    return count;
}

/*
 * Busca que GERA TAREFAS ate "task_depth" niveis de profundidade.
 * Cada chamada recursiva com task_depth > 0 cria uma nova tarefa por
 * ramo; quando task_depth chega a 0, a busca vira sequencial
 * (solve_count) dentro da propria tarefa.
 */
static void solve_tasks(int n, int row, unsigned long long cols,
                         unsigned long long diagL, unsigned long long diagR,
                         unsigned long long full, int task_depth)
{
    if (row == n) {
        #pragma omp atomic
        solution_count++;
        return;
    }

    if (task_depth <= 0) {
        /* Acabou a profundidade de particionamento em tarefas: o resto
         * da arvore e resolvido sequencialmente dentro desta tarefa. */
        long long local = solve_count(n, row, cols, diagL, diagR, full);
        #pragma omp atomic
        solution_count += local;
        return;
    }

    unsigned long long occupied = cols | diagL | diagR;
    unsigned long long available = full & ~occupied;

    while (available) {
        unsigned long long bit = available & (-available);
        available ^= bit;

        /* firstprivate: cada tarefa recebe sua PROPRIA copia dos
         * argumentos no momento da criacao (nao pode ser shared,
         * porque "cols/diagL/diagR/bit" mudam a cada iteracao do
         * while, e a tarefa pode rodar depois, com valores antigos,
         * se nao copiarmos agora). */
        #pragma omp task firstprivate(row, cols, diagL, diagR, full, bit, task_depth)
        {
            solve_tasks(n, row + 1,
                        cols | bit,
                        (diagL | bit) << 1,
                        (diagR | bit) >> 1,
                        full,
                        task_depth - 1);
        }
    }
}

int main(int argc, char *argv[])
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Uso: %s N [task_depth]\n", argv[0]);
        fprintf(stderr, "  N          : tamanho do tabuleiro (numero de rainhas)\n");
        fprintf(stderr, "  task_depth : profundidade ate onde gerar tarefas (opcional)\n");
        return 1;
    }

    int n = atoi(argv[1]);
    if (n <= 0 || n > 32) {
        fprintf(stderr, "N deve estar entre 1 e 32.\n");
        return 1;
    }

    /* Profundidade padrao: gera tarefas o suficiente para dar bom
     * balanceamento sem explodir o overhead de criacao de tarefas.
     * Pode ser ajustada por argumento de linha de comando -- vale a
     * pena testar valores diferentes e reportar o efeito no relatorio
     * (secao 5, balanceamento de carga). */
    int task_depth = (n > 4) ? 3 : (n - 1);
    if (argc == 3) {
        task_depth = atoi(argv[2]);
    }
    if (task_depth < 0) task_depth = 0;
    if (task_depth > n) task_depth = n;

    unsigned long long full = (n == 64) ? ~0ULL : ((1ULL << n) - 1ULL);

    int num_threads = omp_get_max_threads();

    /* ---- Regiao medida: fase computacional completa ----
     * Mesma regiao da versao sequencial: a busca inteira, sem I/O. */
    double t_start = omp_get_wtime();

    #pragma omp parallel
    {
        #pragma omp single
        {
            solve_tasks(n, 0, 0ULL, 0ULL, 0ULL, full, task_depth);
        }
        /* A regiao "single" garante que so uma thread comeca a gerar
         * tarefas; as demais threads da regiao "parallel" ficam
         * disponiveis para EXECUTAR as tarefas geradas (nao criam
         * novas tarefas por conta propria). Ao sair do "parallel",
         * ha uma barreira implicita que so libera quando todas as
         * tarefas (inclusive as criadas por outras tarefas) terminam. */
    }

    double t_end = omp_get_wtime();
    /* ---- Fim da regiao medida ---- */

    printf("N = %d\n", n);
    printf("Threads (OMP_NUM_THREADS / max): %d\n", num_threads);
    printf("Profundidade de tarefas: %d\n", task_depth);
    printf("Solucoes encontradas: %lld\n", solution_count);
    printf("Tempo paralelo: %.6f s\n", t_end - t_start);

    return 0;
}