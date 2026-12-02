/* serial.c - versao SEQUENCIAL (referencia de tempo, de s e de equivalencia).
 * Mesmo nucleo (bf.h), mesma estrategia de linhas ativas, mesmas flags.
 * Uso: ./bf_seq [-R linhas] [-C colunas] [-W pesomax] [-s semente] [-F] [-v]
 *   -F : varredura completa (sem pular linhas): so para validar a otimizacao. */
#include <stdio.h>
#include <time.h>
#include "bf.h"

static double wtime_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + 1e-9 * t.tv_nsec;
}

int main(int argc, char **argv)
{
    long R = 2048, C = 2048;
    int W = 9, full = 0, verbose = 0;
    uint64_t seed = 12345;
    for (int a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "-R") && a + 1 < argc) R = atol(argv[++a]);
        else if (!strcmp(argv[a], "-C") && a + 1 < argc) C = atol(argv[++a]);
        else if (!strcmp(argv[a], "-W") && a + 1 < argc) W = atoi(argv[++a]);
        else if (!strcmp(argv[a], "-s") && a + 1 < argc) seed = strtoull(argv[++a], NULL, 10);
        else if (!strcmp(argv[a], "-F")) full = 1;
        else if (!strcmp(argv[a], "-v")) verbose = 1;
        else { fprintf(stderr, "uso: %s [-R l] [-C c] [-W w] [-s sem] [-F] [-v]\n", argv[0]); return 1; }
    }
    if (R < 1 || C < 3 || W < 1 || W > 255) { fprintf(stderr, "parametros invalidos\n"); return 1; }

    double t0 = wtime_s();
    /* ---- preparo: pesos e distancias iniciais (linhas 1..R; 0 e R+1 = halo INF) */
    uint8_t *w = malloc((size_t)R * C);
    dist_t *A = malloc((size_t)(R + 2) * C * sizeof *A);
    dist_t *B = malloc((size_t)(R + 2) * C * sizeof *B);
    dist_t **rp  = malloc((R + 2) * sizeof *rp);   /* rp[i]  = linha i atual   */
    dist_t **alt = malloc((R + 2) * sizeof *alt);  /* alt[i] = buffer de escrita */
    char *act = calloc(R + 2, 1), *nact = calloc(R + 2, 1);
    if (!w || !A || !B || !rp || !alt || !act || !nact) { fprintf(stderr, "sem memoria\n"); return 1; }
    gera_pesos(w, 0, R, C, W, seed);
    for (size_t k = 0; k < (size_t)(R + 2) * C; k++) A[k] = B[k] = INF;
    for (long i = 0; i < R + 2; i++) { rp[i] = A + i * C; alt[i] = B + i * C; }
    rp[1][0] = 0;                      /* fonte = celula (0,0) */
    act[1] = 1;
    double t1 = wtime_s();

    /* ---- laco de iteracoes */
    long iters = 0;
    for (;;) {
        int changed = 0;
        memset(nact, 0, R + 2);
        for (long i = 1; i <= R; i++) {
            if (!full && !(act[i - 1] | act[i] | act[i + 1])) continue;
            if (relax_row(alt[i], rp[i], rp[i - 1], rp[i + 1], w + (i - 1) * C, C)) {
                nact[i] = 1; changed = 1;
            }
        }
        /* aplica a iteracao: so as linhas que mudaram trocam de buffer */
        for (long i = 1; i <= R; i++)
            if (nact[i]) { dist_t *t = rp[i]; rp[i] = alt[i]; alt[i] = t; }
        char *t = act; act = nact; nact = t;
        iters++;
        if (!changed) break;
    }
    double t2 = wtime_s();

    resumo_t r = {0, 0, 0};
    for (long i = 1; i <= R; i++) resumo_linha(&r, rp[i], i - 1, C);
    double t3 = wtime_s();

    printf("TIME impl=serial total=%.6f setup=%.6f loop=%.6f final=%.6f\n",
           t3 - t0, t1 - t0, t2 - t1, t3 - t2);
    printf("RESULT impl=serial R=%ld C=%ld W=%d seed=%llu iters=%ld sum=%llu maxd=%llu poscheck=%llu\n",
           R, C, W, (unsigned long long)seed, iters, (unsigned long long)r.sum,
           (unsigned long long)r.maxd, (unsigned long long)r.pos);
    (void)verbose;
    return 0;
}
