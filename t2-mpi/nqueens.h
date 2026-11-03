/*
 * nqueens.h - kernel e saco de trabalho compartilhados por serial.c e
 * mestre_escravo.c.
 *
 * Os dois programas incluem este mesmo arquivo e sao compilados com as mesmas
 * flags (ver Makefile), entao o speed-up mede so a paralelizacao: o codigo que
 * resolve uma tarefa e o mesmo byte a byte.
 *
 * Tarefa = uma subarvore da busca: o estado (cols, diagL, diagR) depois de
 * fixar as rainhas das primeiras "depth" linhas. Tarefas sao independentes
 * (mascaras por valor, sem estado compartilhado) e o resultado de uma tarefa
 * e a contagem de solucoes da sua subarvore.
 *
 * Saco de trabalho = lista dessas tarefas na ordem em que enumerate() as
 * encontra. A posicao na lista e a identidade da tarefa: o resultado da
 * tarefa i volta para a posicao i (requisito 3 do enunciado).
 */

#ifndef NQUEENS_H
#define NQUEENS_H

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef unsigned long long u64;

/* Relogio monotonico usado por serial.c (o paralelo usa MPI_Wtime). */
static inline double wtime_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

/* Mascara com os N bits menos significativos em 1 (todas as colunas). */
static inline u64 full_mask(int n)
{
    return (1ULL << n) - 1ULL;   /* n <= 32 (validado nos main) */
}

/* Numero de solucoes da subarvore que parte da linha row. KERNEL: identico
 * ao solve_count de serial.c/parallel.c do T1. */
static long long solve_count(int n, int row, u64 cols, u64 diagL, u64 diagR,
                             u64 full)
{
    if (row == n) {
        return 1;
    }

    u64 occupied = cols | diagL | diagR;
    u64 available = full & ~occupied;
    long long count = 0;

    while (available) {
        /* bit menos significativo livre = proxima coluna a tentar */
        u64 bit = available & (-available);
        available ^= bit;

        count += solve_count(n, row + 1,
                             cols | bit,
                             (diagL | bit) << 1,
                             (diagR | bit) >> 1,
                             full);
    }

    return count;
}

/* ---- saco de trabalho ---------------------------------------------------- */

typedef struct {
    u64 cols;
    u64 diagL;
    u64 diagR;
} subproblem_t;   /* 24 bytes: o que vai na mensagem de uma tarefa */

typedef struct {
    subproblem_t *v;
    long          count;
    long          cap;
} sublist_t;

static void sublist_push(sublist_t *L, u64 cols, u64 diagL, u64 diagR)
{
    if (L->count == L->cap) {
        L->cap = L->cap ? L->cap * 2 : 256;
        L->v = (subproblem_t *)realloc(L->v, (size_t)L->cap * sizeof(subproblem_t));
        if (!L->v) { fprintf(stderr, "Sem memoria para o saco de trabalho.\n"); exit(1); }
    }
    L->v[L->count].cols  = cols;
    L->v[L->count].diagL = diagL;
    L->v[L->count].diagR = diagR;
    L->count++;
}

/* Monta o saco: enumera, na ordem da busca, os estados da linha "depth".
 * Fica FORA da regiao medida nas duas versoes (enunciado, secao 4.3).
 * *early conta solucoes completas encontradas antes de chegar a "depth"
 * (so acontece com depth >= n); elas nao viram tarefa. */
static void enumerate(int n, int row, u64 cols, u64 diagL, u64 diagR,
                      u64 full, int depth, sublist_t *L, long long *early)
{
    if (row == n) {
        (*early)++;
        return;
    }
    if (row == depth) {
        sublist_push(L, cols, diagL, diagR);
        return;
    }

    u64 occupied = cols | diagL | diagR;
    u64 available = full & ~occupied;

    while (available) {
        u64 bit = available & (-available);
        available ^= bit;
        enumerate(n, row + 1, cols | bit, (diagL | bit) << 1, (diagR | bit) >> 1,
                  full, depth, L, early);
    }
}

/* ---- verificacao do resultado ------------------------------------------- */

/* Numero conhecido de solucoes (OEIS A000170); -1 se fora da tabela. */
static long long known_solutions(int n)
{
    static const long long tab[] = {
        0LL, 1LL, 0LL, 0LL, 2LL, 10LL, 4LL, 40LL, 92LL, 352LL, 724LL, 2680LL,
        14200LL, 73712LL, 365596LL, 2279184LL, 14772512LL, 95815104LL,
        666090624LL, 4968057848LL, 39029188884LL, 314666222712LL,
        2691008701644LL, 24233937684440LL, 227514171973736LL,
        2207893435808352LL, 22317699616364044LL, 234907967154122528LL
    };
    if (n < 1 || n > 27) return -1;
    return tab[n];
}

/* Checksum sensivel a posicao: sum (i+1) * contagem[i] (mod 2^64). Se um
 * resultado voltasse para a posicao errada, a soma simples das solucoes nao
 * notaria, mas este checksum mudaria. */
static u64 poscheck(const long long *cnt, long n)
{
    u64 s = 0;
    for (long i = 0; i < n; i++)
        s += (u64)(i + 1) * (u64)cnt[i];
    return s;
}

#endif /* NQUEENS_H */
