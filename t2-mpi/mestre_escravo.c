/*
 * mestre_escravo.c - N-Rainhas em MPI, modelo mestre/escravo (T2).
 *
 * Saco de trabalho: as subarvores da busca depois de fixar as rainhas das
 * primeiras "depth" linhas (nqueens.h). So o mestre (rank 0) guarda o saco.
 * Cada tarefa vai numa mensagem como 3 mascaras de 64 bits (24 bytes) e o
 * resultado de cada tarefa e um long long (8 bytes).
 *
 * Protocolo (iniciativa do escravo):
 *
 *   escravo -> mestre  TAG_REQUEST  mensagem vazia, so no inicio: "estou livre"
 *   escravo -> mestre  TAG_RESULT   m contagens (uma por tarefa do lote); vale
 *                                   tambem como pedido do proximo lote
 *   mestre  -> escravo TAG_WORK     m tarefas (3*m u64) = um lote
 *   mestre  -> escravo TAG_STOP     mensagem vazia: saco vazio, pode terminar
 *
 * O mestre recebe com MPI_ANY_SOURCE/MPI_ANY_TAG, entao atende por ordem de
 * chegada. Para saber onde guardar um resultado, o mestre lembra qual lote
 * entregou a cada escravo (cstart/clen): o resultado da tarefa i vai para
 * results[i], a mesma posicao que ela ocupa no saco (ordem preservada).
 * O programa funciona com qualquer P >= 2 e qualquer numero de tarefas: se
 * o saco acabar antes, os escravos que sobram recebem TAG_STOP ja no primeiro
 * pedido; o ultimo lote pode ser menor que G.
 *
 *   mpirun -n P ./nqueens_mpi N [opcoes]
 *
 *   -d D  profundidade de corte das tarefas (default 4)
 *   -g G  GRANULARIDADE: tarefas por mensagem (default 1)
 *   -r R  replicas independentes do tabuleiro (escalabilidade fraca: R = P
 *         multiplica o numero de tarefas por P sem mudar o custo de cada uma)
 *   -T S  rotulo livre repetido na linha RESULT
 *   -v    estatisticas por escravo e ocupacao do mestre (usa timers extras)
 *
 * Regiao medida (MPI_Wtime no mestre): do inicio da distribuicao ate a
 * chegada do ultimo resultado. Montagem do saco, MPI_Bcast dos parametros,
 * barreira inicial, verificacao e estatisticas ficam fora.
 */

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nqueens.h"

/* Significado de cada tag. Valores distintos para que MPI_ANY_TAG no mestre e
 * nos escravos possa ser desambiguado pelo status.MPI_TAG. */
enum {
    TAG_REQUEST = 1,   /* escravo -> mestre: pedido inicial, sem dados          */
    TAG_RESULT  = 2,   /* escravo -> mestre: resultados do lote + novo pedido   */
    TAG_WORK    = 3,   /* mestre -> escravo: lote de tarefas                    */
    TAG_STOP    = 4    /* mestre -> escravo: saco vazio, encerrar               */
};

#define DEFAULT_DEPTH 4   /* mantenha igual a serial.c */

/* Estatistica de um escravo, em doubles para viajar num unico MPI_Gather. */
typedef struct {
    double tasks;    /* tarefas resolvidas                                    */
    double chunks;   /* lotes (mensagens de trabalho) recebidos               */
    double busy;     /* tempo dentro de solve_count                           */
    double t_end;    /* instante (desde a barreira) em que recebeu TAG_STOP   */
} slave_stat_t;

static void die(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    MPI_Abort(MPI_COMM_WORLD, 1);
}

int main(int argc, char *argv[])
{
    MPI_Init(&argc, &argv);
    int rank, size;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    /* ---- argumentos: so o rank 0 le a linha de comando; os outros recebem
     *      os valores por MPI_Bcast (nao dependemos de argv em todos os ranks) */
    int params[5] = { 0, DEFAULT_DEPTH, 1, 1, 0 };   /* n, depth, g, reps, verbose */
    char tag[32] = "-";

    if (rank == 0) {
        if (size < 2) die("E preciso pelo menos 2 processos (1 mestre + 1 escravo).");
        if (argc < 2) {
            fprintf(stderr, "Uso: mpirun -n P %s N [-d depth] [-g tarefas_por_mensagem] "
                            "[-r replicas] [-T tag] [-v]\n", argv[0]);
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
        params[0] = atoi(argv[1]);
        if (params[0] <= 0 || params[0] > 32) die("N deve estar entre 1 e 32.");
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "-d") && i + 1 < argc)      params[1] = atoi(argv[++i]);
            else if (!strcmp(argv[i], "-g") && i + 1 < argc) params[2] = atoi(argv[++i]);
            else if (!strcmp(argv[i], "-r") && i + 1 < argc) params[3] = atoi(argv[++i]);
            else if (!strcmp(argv[i], "-T") && i + 1 < argc) { strncpy(tag, argv[++i], 31); tag[31] = 0; }
            else if (!strcmp(argv[i], "-v"))                 params[4] = 1;
            else { fprintf(stderr, "Argumento desconhecido: %s\n", argv[i]);
                   MPI_Abort(MPI_COMM_WORLD, 1); }
        }
        if (params[1] < 0) params[1] = 0;
        if (params[1] > params[0]) params[1] = params[0];
        if (params[2] < 1) params[2] = 1;
        if (params[3] < 1) params[3] = 1;
    }
    MPI_Bcast(params, 5, MPI_INT, 0, MPI_COMM_WORLD);
    MPI_Bcast(tag, 32, MPI_CHAR, 0, MPI_COMM_WORLD);

    const int n = params[0], depth = params[1], G = params[2], reps = params[3];
    const int verbose = params[4];
    const u64 full = full_mask(n);

    /* Distribuicao dos processos pelos nos (fora da regiao medida). */
    char myhost[MPI_MAX_PROCESSOR_NAME] = {0};
    int hlen;
    MPI_Get_processor_name(myhost, &hlen);
    char *hosts = NULL;
    if (rank == 0) hosts = (char *)calloc((size_t)size, MPI_MAX_PROCESSOR_NAME);
    MPI_Gather(myhost, MPI_MAX_PROCESSOR_NAME, MPI_CHAR,
               hosts, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, 0, MPI_COMM_WORLD);

    /* ======================= MESTRE ======================================= */
    if (rank == 0) {
        /* Monta o saco FORA da regiao medida (como serial.c). */
        sublist_t L = { NULL, 0, 0 };
        long long early = 0;
        enumerate(n, 0, 0ULL, 0ULL, 0ULL, full, depth, &L, &early);
        const long nsub = L.count;
        const long ntasks = nsub * reps;               /* tarefa i = L.v[i % nsub] */
        const long nchunks = (ntasks + G - 1) / G;

        long long *results = (long long *)calloc((size_t)(ntasks > 0 ? ntasks : 1), sizeof(long long));
        long long *rbuf = (long long *)malloc((size_t)G * sizeof(long long));
        u64 *wbuf = (u64 *)malloc((size_t)G * 3 * sizeof(u64));
        long *cstart = (long *)calloc((size_t)size, sizeof(long));  /* 1a tarefa do lote do escravo */
        long *clen = (long *)calloc((size_t)size, sizeof(long));    /* tamanho do lote em curso      */
        if (!results || !rbuf || !wbuf || !cstart || !clen) die("Sem memoria no mestre.");

        long next = 0;            /* proxima tarefa ainda no saco              */
        long chunks_done = 0;     /* lotes cujo resultado ja chegou            */
        long msgs_in = 0;         /* mensagens recebidas (pedidos + resultados) */
        int active = size - 1;    /* escravos que ainda nao receberam TAG_STOP */
        double wait = 0.0;        /* tempo bloqueado em MPI_Recv (so com -v)   */

        MPI_Barrier(MPI_COMM_WORLD);                   /* todos prontos; fora da regiao */
        double t_start = MPI_Wtime();
        double t_last = t_start;                       /* chegada do ultimo resultado    */

        while (active > 0) {
            MPI_Status st;
            double w0 = verbose ? MPI_Wtime() : 0.0;
            /* Por ordem de chegada: quem ficar pronto primeiro e atendido primeiro. */
            MPI_Recv(rbuf, G, MPI_LONG_LONG, MPI_ANY_SOURCE, MPI_ANY_TAG,
                     MPI_COMM_WORLD, &st);
            if (verbose) wait += MPI_Wtime() - w0;
            msgs_in++;
            const int src = st.MPI_SOURCE;

            if (st.MPI_TAG == TAG_RESULT) {
                int cnt;
                MPI_Get_count(&st, MPI_LONG_LONG, &cnt);
                if (cnt != clen[src]) die("Resultado com tamanho diferente do lote entregue.");
                /* ordem preservada: o resultado volta para a posicao de origem */
                memcpy(&results[cstart[src]], rbuf, (size_t)cnt * sizeof(long long));
                clen[src] = 0;
                if (++chunks_done == nchunks) t_last = MPI_Wtime();
            } else if (st.MPI_TAG != TAG_REQUEST) {
                die("Tag inesperada recebida pelo mestre.");
            }

            /* O resultado (ou o pedido inicial) pede o proximo lote. */
            if (next < ntasks) {
                long m = ntasks - next < G ? ntasks - next : G;   /* ultimo lote pode ser menor */
                for (long k = 0; k < m; k++) {
                    const subproblem_t *sp = &L.v[(next + k) % nsub];
                    wbuf[3 * k]     = sp->cols;
                    wbuf[3 * k + 1] = sp->diagL;
                    wbuf[3 * k + 2] = sp->diagR;
                }
                cstart[src] = next;
                clen[src] = m;
                MPI_Send(wbuf, (int)(3 * m), MPI_UNSIGNED_LONG_LONG, src, TAG_WORK,
                         MPI_COMM_WORLD);
                next += m;
            } else {
                /* saco vazio: mensagem de termino, distinguida pela tag */
                MPI_Send(rbuf, 0, MPI_LONG_LONG, src, TAG_STOP, MPI_COMM_WORLD);
                active--;
            }
        }
        double t_loop_end = verbose ? MPI_Wtime() : t_last;
        double elapsed = t_last - t_start;

        /* ---- fora da regiao medida: verificacao e relatorio ---- */
        long long sum = 0;
        for (long i = 0; i < ntasks; i++) sum += results[i];
        long long total = sum + early * reps;
        u64 pc = poscheck(results, ntasks);
        long long expect = known_solutions(n);
        const char *known = (expect < 0) ? "na" : (total == expect * reps ? "ok" : "FAIL");
        long long sumcnt1 = 0;
        for (long i = 0; i < nsub; i++) sumcnt1 += results[i];

        slave_stat_t zero = {0, 0, 0, 0};
        slave_stat_t *stats = (slave_stat_t *)calloc((size_t)size, sizeof(slave_stat_t));
        MPI_Gather(&zero, 4, MPI_DOUBLE, stats, 4, MPI_DOUBLE, 0, MPI_COMM_WORLD);

        /* nos distintos e quantos processos em cada um */
        printf("N = %d | processos = %d (1 mestre + %d escravos) | profundidade = %d | "
               "granularidade = %d tarefa(s)/mensagem | replicas = %d\n",
               n, size, size - 1, depth, G, reps);
        for (int r = 0; r < size; r++) {
            const char *h = hosts + (size_t)r * MPI_MAX_PROCESSOR_NAME;
            int first = 1;
            for (int q = 0; q < r; q++)
                if (!strcmp(h, hosts + (size_t)q * MPI_MAX_PROCESSOR_NAME)) { first = 0; break; }
            if (!first) continue;
            int cntp = 0, lo = r, hi = r;
            for (int q = 0; q < size; q++)
                if (!strcmp(h, hosts + (size_t)q * MPI_MAX_PROCESSOR_NAME)) { cntp++; hi = q; }
            printf("PLACEMENT host=%s procs=%d ranks=%d..%d\n", h, cntp, lo, hi);
        }
        printf("Tarefas: %ld por replica, %ld no total, em %ld mensagens de trabalho\n",
               nsub, ntasks, nchunks);
        printf("Solucoes encontradas: %lld (conferencia com valor conhecido: %s)\n", total, known);
        printf("Tempo paralelo: %.6f s\n", elapsed);

        char extra[256] = "";
        if (verbose && size > 1) {
            double tmin = 1e300, tmax = 0, tsum = 0, bmin = 1e300, bmax = 0, bsum = 0;
            double emin = 1e300, emax = 0;
            for (int r = 1; r < size; r++) {
                const slave_stat_t *s = &stats[r];
                printf("SLAVE rank=%d host=%s tasks=%.0f chunks=%.0f busy=%.6f idle=%.6f t_end=%.6f\n",
                       r, hosts + (size_t)r * MPI_MAX_PROCESSOR_NAME, s->tasks, s->chunks,
                       s->busy, s->t_end - s->busy, s->t_end);
                if (s->tasks < tmin) tmin = s->tasks;
                if (s->tasks > tmax) tmax = s->tasks;
                tsum += s->tasks;
                if (s->busy < bmin) bmin = s->busy;
                if (s->busy > bmax) bmax = s->busy;
                bsum += s->busy;
                if (s->t_end < emin) emin = s->t_end;
                if (s->t_end > emax) emax = s->t_end;
            }
            double bmean = bsum / (size - 1);
            double loop = t_loop_end - t_start;
            printf("BALANCE slaves=%d tasks_min=%.0f tasks_max=%.0f tasks_mean=%.1f "
                   "busy_min=%.6f busy_max=%.6f busy_mean=%.6f imbalance=%.4f tail=%.6f\n",
                   size - 1, tmin, tmax, tsum / (size - 1), bmin, bmax, bmean,
                   bmean > 0 ? bmax / bmean : 0.0, emax - emin);
            printf("MASTER msgs=%ld wait=%.6f loop=%.6f util=%.4f us_per_msg=%.2f\n",
                   msgs_in, wait, loop, loop > 0 ? 1.0 - wait / loop : 0.0,
                   msgs_in ? 1e6 * (loop - wait) / msgs_in : 0.0);
            snprintf(extra, sizeof extra, " imbalance=%.4f tail=%.6f master_util=%.4f",
                     bmean > 0 ? bmax / bmean : 0.0, emax - emin,
                     loop > 0 ? 1.0 - wait / loop : 0.0);
        }

        /* linha de formato fixo lida por analisa.py */
        printf("RESULT version=mpi tag=%s n=%d reps=%d procs=%d depth=%d g=%d ntasks=%ld nsub=%ld "
               "nchunks=%ld solutions=%lld early=%lld sumcnt1=%lld poscheck=%llu known=%s "
               "time=%.6f verbose=%d%s\n",
               tag, n, reps, size, depth, G, ntasks, nsub, nchunks, total, early, sumcnt1,
               pc, known, elapsed, verbose, extra);

        free(stats); free(hosts); free(results); free(rbuf); free(wbuf);
        free(cstart); free(clen); free(L.v);
    }
    /* ======================= ESCRAVO ====================================== */
    else {
        long long *res = (long long *)malloc((size_t)G * sizeof(long long));
        u64 *wbuf = (u64 *)malloc((size_t)G * 3 * sizeof(u64));
        if (!res || !wbuf) die("Sem memoria no escravo.");

        slave_stat_t me = {0, 0, 0, 0};

        MPI_Barrier(MPI_COMM_WORLD);
        double t0 = verbose ? MPI_Wtime() : 0.0;

        /* Pedido inicial: mensagem vazia, tag TAG_REQUEST. */
        MPI_Send(res, 0, MPI_LONG_LONG, 0, TAG_REQUEST, MPI_COMM_WORLD);

        for (;;) {
            MPI_Status st;
            MPI_Recv(wbuf, 3 * G, MPI_UNSIGNED_LONG_LONG, 0, MPI_ANY_TAG,
                     MPI_COMM_WORLD, &st);
            if (st.MPI_TAG == TAG_STOP) break;              /* saco vazio */
            if (st.MPI_TAG != TAG_WORK) die("Tag inesperada recebida por um escravo.");

            int cnt;
            MPI_Get_count(&st, MPI_UNSIGNED_LONG_LONG, &cnt);
            const int m = cnt / 3;                          /* tarefas no lote */

            double a = verbose ? MPI_Wtime() : 0.0;
            for (int k = 0; k < m; k++)
                res[k] = solve_count(n, depth, wbuf[3 * k], wbuf[3 * k + 1],
                                     wbuf[3 * k + 2], full);
            if (verbose) { me.busy += MPI_Wtime() - a; me.tasks += m; me.chunks += 1; }

            /* Resultado do lote = tambem o pedido do proximo. */
            MPI_Send(res, m, MPI_LONG_LONG, 0, TAG_RESULT, MPI_COMM_WORLD);
        }
        if (verbose) me.t_end = MPI_Wtime() - t0;

        MPI_Gather(&me, 4, MPI_DOUBLE, NULL, 4, MPI_DOUBLE, 0, MPI_COMM_WORLD);
        free(res); free(wbuf);
    }

    MPI_Finalize();
    return 0;
}
