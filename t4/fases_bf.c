/* fases_bf.c - Bellman-Ford em grade com MPI, modelo de FASES PARALELAS (T4).
 *
 * Decomposicao: faixas contiguas de linhas; cada processo tem ~R/P linhas mais
 * uma linha-fantasma (halo) acima e uma abaixo, copias das bordas dos vizinhos.
 * Todos repetem, ate nenhuma distancia mudar:
 *   fase 1  computacao local : relaxa as linhas ativas da propria faixa
 *   fase 2  verificacao      : MPI_Allreduce(MAX) das flags "mudei" (ou P Bcasts, -c bcast)
 *   fase 3  troca            : MPI_Sendrecv das linhas de borda com os 2 vizinhos
 * Uso: mpirun/srun ./bf_mpi [-R l] [-C c] [-W w] [-s sem] [-c allreduce|bcast] [-v]
 */
#include <mpi.h>
#include <stdio.h>
#include "bf.h"

enum { COLL_ALLREDUCE = 0, COLL_BCAST = 1 };

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);
    int me, P;
    MPI_Comm_rank(MPI_COMM_WORLD, &me);
    MPI_Comm_size(MPI_COMM_WORLD, &P);

    /* So o rank 0 le a linha de comando; os parametros vao a todos por Bcast. */
    long long prm[6] = {2048, 2048, 9, 12345, COLL_ALLREDUCE, 0};  /* R C W seed coll verbose */
    if (me == 0) {
        for (int a = 1; a < argc; a++) {
            if (!strcmp(argv[a], "-R") && a + 1 < argc) prm[0] = atoll(argv[++a]);
            else if (!strcmp(argv[a], "-C") && a + 1 < argc) prm[1] = atoll(argv[++a]);
            else if (!strcmp(argv[a], "-W") && a + 1 < argc) prm[2] = atoll(argv[++a]);
            else if (!strcmp(argv[a], "-s") && a + 1 < argc) prm[3] = atoll(argv[++a]);
            else if (!strcmp(argv[a], "-c") && a + 1 < argc) {
                a++;
                if (!strcmp(argv[a], "bcast")) prm[4] = COLL_BCAST;
                else if (!strcmp(argv[a], "allreduce")) prm[4] = COLL_ALLREDUCE;
                else prm[0] = -1;
            }
            else if (!strcmp(argv[a], "-v")) prm[5] = 1;
            else prm[0] = -1;
        }
        if (prm[0] < P || prm[1] < 3 || prm[2] < 1 || prm[2] > 255) {
            fprintf(stderr, "parametros invalidos (precisa R >= P, C >= 3, 1 <= W <= 255)\n");
            prm[0] = -1;
        }
    }
    MPI_Bcast(prm, 6, MPI_LONG_LONG, 0, MPI_COMM_WORLD);
    if (prm[0] < 0) { MPI_Finalize(); return 1; }
    const long R = prm[0], C = prm[1];
    const int W = (int)prm[2], coll = (int)prm[4], verbose = (int)prm[5];
    const uint64_t seed = (uint64_t)prm[3];

    /* Colocacao dos processos: quantos nos distintos e quantos por no. */
    char host[MPI_MAX_PROCESSOR_NAME] = {0};
    int hl;
    MPI_Get_processor_name(host, &hl);
    char *hosts = me == 0 ? calloc((size_t)P, MPI_MAX_PROCESSOR_NAME) : NULL;
    MPI_Gather(host, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, hosts, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, 0, MPI_COMM_WORLD);
    if (me == 0) {
        int nn = 0;
        for (int r = 0; r < P; r++) {
            int novo = 1;
            for (int q = 0; q < r; q++)
                if (!strcmp(hosts + (size_t)r * MPI_MAX_PROCESSOR_NAME, hosts + (size_t)q * MPI_MAX_PROCESSOR_NAME)) { novo = 0; break; }
            nn += novo;
        }
        printf("HOSTS P=%d nos=%d rank0=%s\n", P, nn, host);
    }

    /* Faixa de linhas deste processo: [g0, g0+nloc). */
    const long base = R / P, rem = R % P;
    const long nloc = base + (me < rem ? 1 : 0);
    const long g0 = me * base + (me < rem ? me : rem);
    const int up = me > 0 ? me - 1 : MPI_PROC_NULL;
    const int dn = me < P - 1 ? me + 1 : MPI_PROC_NULL;

    MPI_Barrier(MPI_COMM_WORLD);
    const double t0 = MPI_Wtime();

    /* ---- preparo (local; so a propria faixa) ---- */
    uint8_t *w = malloc((size_t)nloc * C);
    dist_t *A = malloc((size_t)nloc * C * sizeof *A);
    dist_t *B = malloc((size_t)nloc * C * sizeof *B);
    dist_t *halo = malloc((size_t)4 * C * sizeof *halo);  /* topo, base, e 2 de recepcao */
    dist_t **rp  = malloc((nloc + 2) * sizeof *rp);
    dist_t **alt = malloc((nloc + 2) * sizeof *alt);
    char *act = calloc(nloc + 2, 1), *nact = calloc(nloc + 2, 1);
    if (!w || !A || !B || !halo || !rp || !alt || !act || !nact) {
        fprintf(stderr, "rank %d: sem memoria\n", me);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }
    gera_pesos(w, g0, nloc, C, W, seed);
    for (size_t k = 0; k < (size_t)nloc * C; k++) A[k] = B[k] = INF;
    for (size_t k = 0; k < (size_t)4 * C; k++) halo[k] = INF;
    for (long i = 1; i <= nloc; i++) { rp[i] = A + (i - 1) * C; alt[i] = B + (i - 1) * C; }
    rp[0] = halo; rp[nloc + 1] = halo + C;
    dist_t *rx_top = halo + 2 * C, *rx_bot = halo + 3 * C;   /* buffers de recepcao */
    if (g0 == 0) { rp[1][0] = 0; act[1] = 1; }               /* fonte: celula (0,0) */
    const double t1 = MPI_Wtime();

    /* ---- laco das fases paralelas ---- */
    double tc = 0, tv = 0, tx = 0;
    long iters = 0;
    for (;;) {
        /* FASE 1: computacao local */
        double a = MPI_Wtime();
        int changed = 0;
        memset(nact, 0, nloc + 2);
        for (long i = 1; i <= nloc; i++) {
            if (!(act[i - 1] | act[i] | act[i + 1])) continue;
            if (relax_row(alt[i], rp[i], rp[i - 1], rp[i + 1], w + (i - 1) * C, C)) {
                nact[i] = 1; changed = 1;
            }
        }
        for (long i = 1; i <= nloc; i++)
            if (nact[i]) { dist_t *t = rp[i]; rp[i] = alt[i]; alt[i] = t; }
        { char *t = act; act = nact; nact = t; }
        iters++;
        double b = MPI_Wtime();
        tc += b - a;

        /* FASE 2: verificacao da parada - todos decidem JUNTOS */
        int any = 0;
        if (coll == COLL_ALLREDUCE) {
            MPI_Allreduce(&changed, &any, 1, MPI_INT, MPI_MAX, MPI_COMM_WORLD);
        } else {                                   /* alternativa: P broadcasts */
            for (int r = 0; r < P; r++) {
                int f = (r == me) ? changed : 0;
                MPI_Bcast(&f, 1, MPI_INT, r, MPI_COMM_WORLD);
                any |= f;
            }
        }
        double c = MPI_Wtime();
        tv += c - b;
        if (!any) break;

        /* FASE 3: troca de bordas com os vizinhos (MPI_PROC_NULL nas pontas) */
        MPI_Sendrecv(rp[1],    (int)C, MPI_UINT32_T, up, 0,
                     rx_bot,   (int)C, MPI_UINT32_T, dn, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Sendrecv(rp[nloc], (int)C, MPI_UINT32_T, dn, 1,
                     rx_top,   (int)C, MPI_UINT32_T, up, 1, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        if (dn != MPI_PROC_NULL && memcmp(rx_bot, rp[nloc + 1], (size_t)C * sizeof(dist_t)) != 0) {
            dist_t *t = rp[nloc + 1]; rp[nloc + 1] = rx_bot; rx_bot = t; act[nloc + 1] = 1;
        }
        if (up != MPI_PROC_NULL && memcmp(rx_top, rp[0], (size_t)C * sizeof(dist_t)) != 0) {
            dist_t *t = rp[0]; rp[0] = rx_top; rx_top = t; act[0] = 1;
        }
        tx += MPI_Wtime() - c;
    }
    const double t2 = MPI_Wtime();

    /* ---- resumo final (resultado igual ao da sequencial) ---- */
    resumo_t r = {0, 0, 0}, g = {0, 0, 0};
    for (long i = 1; i <= nloc; i++) resumo_linha(&r, rp[i], g0 + i - 1, C);
    MPI_Reduce(&r.sum,  &g.sum,  1, MPI_UINT64_T, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&r.pos,  &g.pos,  1, MPI_UINT64_T, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&r.maxd, &g.maxd, 1, MPI_UINT64_T, MPI_MAX, 0, MPI_COMM_WORLD);
    const double t3 = MPI_Wtime();

    /* ---- tempos: media/minimo/maximo entre os processos, por fase ---- */
    double v[6] = {t1 - t0, tc, tv, tx, t3 - t2, t3 - t0}, vs[6], vmn[6], vmx[6];
    MPI_Reduce(v, vs,  6, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(v, vmn, 6, MPI_DOUBLE, MPI_MIN, 0, MPI_COMM_WORLD);
    MPI_Reduce(v, vmx, 6, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    double *pr = verbose && me == 0 ? malloc((size_t)P * 3 * sizeof *pr) : NULL;
    if (verbose) { double mine[3] = {tc, tv, tx}; MPI_Gather(mine, 3, MPI_DOUBLE, pr, 3, MPI_DOUBLE, 0, MPI_COMM_WORLD); }

    if (me == 0) {
        printf("TIME impl=mpi P=%d total=%.6f\n", P, vmx[5]);
        printf("PHASES P=%d coll=%s setup=%.6f comp_mean=%.6f comp_min=%.6f comp_max=%.6f "
               "ver_mean=%.6f ver_min=%.6f ver_max=%.6f exch_mean=%.6f exch_min=%.6f exch_max=%.6f final=%.6f\n",
               P, coll == COLL_ALLREDUCE ? "allreduce" : "bcast", vs[0] / P,
               vs[1] / P, vmn[1], vmx[1], vs[2] / P, vmn[2], vmx[2], vs[3] / P, vmn[3], vmx[3], vmx[4]);
        printf("RESULT impl=mpi R=%ld C=%ld W=%d seed=%llu iters=%ld sum=%llu maxd=%llu poscheck=%llu\n",
               R, C, W, (unsigned long long)seed, iters, (unsigned long long)g.sum,
               (unsigned long long)g.maxd, (unsigned long long)g.pos);
        if (verbose)
            for (int q = 0; q < P; q++)
                printf("RANKT rank=%d host=%s comp=%.6f ver=%.6f exch=%.6f\n", q,
                       hosts + (size_t)q * MPI_MAX_PROCESSOR_NAME, pr[3 * q], pr[3 * q + 1], pr[3 * q + 2]);
    }
    MPI_Finalize();
    return 0;
}
