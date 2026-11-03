/*
 * serial.c - versao sequencial de referencia (T1 do T2) das N-Rainhas.
 *
 * Resolve exatamente as mesmas tarefas da versao MPI (mestre_escravo.c), na
 * mesma ordem, com o mesmo kernel (nqueens.h): monta o saco de subarvores
 * (rainhas fixadas nas primeiras "depth" linhas) e resolve uma a uma.
 *
 * Regiao medida: so a resolucao das tarefas (todas as replicas). A montagem
 * do saco fica fora, como o enunciado pede para as duas versoes. A mudanca
 * em relacao ao serial.c anterior: aquela versao fazia a enumeracao dentro da
 * regiao medida.
 *
 *   ./nqueens_seq N [-d D] [-r R] [-T tag] [-v]
 *
 *   -d D  profundidade de corte das tarefas (default 4; igual ao paralelo)
 *   -r R  replicas independentes do tabuleiro (escalabilidade fraca)
 *   -T S  rotulo livre repetido na linha RESULT (ex.: serial)
 *   -v    mede cada tarefa: tempo medio/minimo/maximo (para a razao
 *         computacao/comunicacao). O timer dentro do laco acrescenta algumas
 *         dezenas de ns por tarefa; a linha RESULT sai com timed=1 e esse
 *         tempo NAO deve ser usado como T1.
 *
 * Saida verificavel: solucoes, comparacao com o valor conhecido e poscheck.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nqueens.h"

#define DEFAULT_DEPTH 4   /* mantenha igual a mestre_escravo.c */

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Uso: %s N [-d depth] [-r replicas] [-T tag] [-v]\n", argv[0]);
        return 1;
    }

    int n = atoi(argv[1]);
    if (n <= 0 || n > 32) {
        fprintf(stderr, "N deve estar entre 1 e 32.\n");
        return 1;
    }

    int depth = DEFAULT_DEPTH, reps = 1, timed = 0;
    const char *tag = "-";

    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "-d") && i + 1 < argc)      depth = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-r") && i + 1 < argc) reps  = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-T") && i + 1 < argc) tag   = argv[++i];
        else if (!strcmp(argv[i], "-v"))                 timed = 1;
        else { fprintf(stderr, "Argumento desconhecido: %s\n", argv[i]); return 1; }
    }
    if (reps < 1) reps = 1;
    if (depth < 0) depth = 0;
    if (depth > n) depth = n;

    u64 full = full_mask(n);

    /* ---- fora da regiao medida: montagem do saco e dos buffers ---- */
    sublist_t L = { NULL, 0, 0 };
    long long early = 0;
    enumerate(n, 0, 0ULL, 0ULL, 0ULL, full, depth, &L, &early);
    long nsub = L.count;
    long ntasks = nsub * reps;

    long long *cnt = (long long *)calloc((size_t)(ntasks > 0 ? ntasks : 1), sizeof(long long));
    double *tt = timed ? (double *)calloc((size_t)(nsub > 0 ? nsub : 1), sizeof(double)) : NULL;
    if (!cnt || (timed && !tt)) { fprintf(stderr, "Sem memoria.\n"); return 1; }

    /* ---- regiao medida: resolver todas as tarefas ---- */
    double t_start = wtime_s();

    for (int r = 0; r < reps; r++) {
        /* volatile: as replicas sao chamadas identicas a uma funcao pura;
         * sem isso o -O3 poderia resolver uma vez e multiplicar. */
        int nv = *(volatile int *)&n;
        for (long i = 0; i < nsub; i++) {
            double a = timed ? wtime_s() : 0.0;
            cnt[(long)r * nsub + i] = solve_count(nv, depth, L.v[i].cols, L.v[i].diagL,
                                                  L.v[i].diagR, full);
            if (timed && r == 0) tt[i] = wtime_s() - a;
        }
    }

    double t_end = wtime_s();
    double elapsed = t_end - t_start;

    /* ---- fora da regiao medida: verificacao ---- */
    long long sum = 0;
    for (long i = 0; i < ntasks; i++) sum += cnt[i];
    long long total = sum + early * reps;
    u64 pc = poscheck(cnt, ntasks);
    long long expect = known_solutions(n);
    const char *known = (expect < 0) ? "na" : (total == expect * reps ? "ok" : "FAIL");

    printf("N = %d | profundidade = %d | replicas = %d\n", n, depth, reps);
    printf("Tarefas (subarvores): %ld por replica, %ld no total\n", nsub, ntasks);
    printf("Solucoes encontradas: %lld (conferencia com valor conhecido: %s)\n", total, known);
    printf("Tempo sequencial (T1): %.6f s%s\n", elapsed,
           timed ? "  [com timer por tarefa: nao usar como T1]" : "");

    if (timed && nsub > 0) {
        double s = 0, mn = tt[0], mx = tt[0];
        for (long i = 0; i < nsub; i++) {
            s += tt[i];
            if (tt[i] < mn) mn = tt[i];
            if (tt[i] > mx) mx = tt[i];
        }
        printf("TASKTIME nsub=%ld mean=%.9f min=%.9f max=%.9f max_over_mean=%.2f\n",
               nsub, s / nsub, mn, mx, (s > 0) ? mx / (s / nsub) : 0.0);
    }

    /* linha de formato fixo lida por analisa.py. sumcnt = soma das contagens
     * de uma replica (permite recalcular o poscheck esperado de qualquer
     * replica sem rodar a sequencial de novo). */
    long long sumcnt1 = 0;
    for (long i = 0; i < nsub; i++) sumcnt1 += cnt[i];
    printf("RESULT version=seq tag=%s n=%d reps=%d procs=1 depth=%d g=- ntasks=%ld nsub=%ld "
           "solutions=%lld early=%lld sumcnt1=%lld poscheck=%llu known=%s time=%.6f timed=%d\n",
           tag, n, reps, depth, ntasks, nsub, total, early, sumcnt1, pc, known,
           elapsed, timed);

    free(cnt);
    free(tt);
    free(L.v);
    return 0;
}
