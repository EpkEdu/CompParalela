/*
 * pingpong.c - custo de uma ida e volta de mensagem do mesmo tamanho das do
 * mestre/escravo (enunciado, secao 5, "Granularidade e balanceamento (a)").
 *
 * O rank 0 faz, com cada outro rank k, a troca real do protocolo:
 *     ida:   G tarefas = G * 24 bytes   (mestre -> escravo, como TAG_WORK)
 *     volta: G resultados = G * 8 bytes (escravo -> mestre, como TAG_RESULT)
 * e mede o tempo medio da ida e volta. Lancar com a MESMA distribuicao de
 * processos da execucao medida (ex.: 32 processos em 2 nos) mostra o custo
 * dentro do no (peer no mesmo no do rank 0) e entre os nos.
 *
 *   srun ... ./pingpong [-g G] [-i iteracoes] [-T tag]
 *
 * Saida: uma linha PINGPONG por par e uma linha PINGPONG_SUMMARY.
 */

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG_PING 11
#define TAG_PONG 12

int main(int argc, char *argv[])
{
    MPI_Init(&argc, &argv);
    int rank, size;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int G = 1, iters = 20000;
    char tag[32] = "-";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-g") && i + 1 < argc)      G = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-i") && i + 1 < argc) iters = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-T") && i + 1 < argc) { strncpy(tag, argv[++i], 31); tag[31] = 0; }
    }
    if (G < 1) G = 1;
    if (iters < 1) iters = 1;
    if (size < 2) {
        if (rank == 0) fprintf(stderr, "Precisa de pelo menos 2 processos.\n");
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    char host[MPI_MAX_PROCESSOR_NAME] = {0};
    int hlen;
    MPI_Get_processor_name(host, &hlen);
    char *hosts = (char *)calloc((size_t)size, MPI_MAX_PROCESSOR_NAME);
    MPI_Allgather(host, MPI_MAX_PROCESSOR_NAME, MPI_CHAR,
                  hosts, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, MPI_COMM_WORLD);

    const int out_n = 3 * G;   /* u64 da ida   (G * 24 bytes) */
    const int back_n = G;      /* i64 da volta (G * 8 bytes)  */
    unsigned long long *out = (unsigned long long *)calloc((size_t)out_n, sizeof(*out));
    long long *back = (long long *)calloc((size_t)back_n, sizeof(*back));

    double intra_sum = 0, inter_sum = 0;
    int intra_n = 0, inter_n = 0;
    const int warm = iters / 10 + 10;

    for (int peer = 1; peer < size; peer++) {
        MPI_Barrier(MPI_COMM_WORLD);
        if (rank == 0) {
            double t0 = 0;
            for (int it = 0; it < warm + iters; it++) {
                if (it == warm) t0 = MPI_Wtime();
                MPI_Send(out, out_n, MPI_UNSIGNED_LONG_LONG, peer, TAG_PING, MPI_COMM_WORLD);
                MPI_Recv(back, back_n, MPI_LONG_LONG, peer, TAG_PONG, MPI_COMM_WORLD,
                         MPI_STATUS_IGNORE);
            }
            double rtt = (MPI_Wtime() - t0) / iters;
            int same = !strcmp(host, hosts + (size_t)peer * MPI_MAX_PROCESSOR_NAME);
            if (same) { intra_sum += rtt; intra_n++; } else { inter_sum += rtt; inter_n++; }
            printf("PINGPONG tag=%s peer=%d host=%s same_node=%d g=%d bytes_out=%d bytes_back=%d "
                   "rtt_us=%.3f\n", tag, peer,
                   hosts + (size_t)peer * MPI_MAX_PROCESSOR_NAME, same, G, 24 * G, 8 * G,
                   rtt * 1e6);
        } else if (rank == peer) {
            for (int it = 0; it < warm + iters; it++) {
                MPI_Recv(out, out_n, MPI_UNSIGNED_LONG_LONG, 0, TAG_PING, MPI_COMM_WORLD,
                         MPI_STATUS_IGNORE);
                MPI_Send(back, back_n, MPI_LONG_LONG, 0, TAG_PONG, MPI_COMM_WORLD);
            }
        }
    }

    if (rank == 0)
        printf("PINGPONG_SUMMARY tag=%s procs=%d g=%d bytes_out=%d bytes_back=%d "
               "intra_n=%d intra_mean_us=%.3f inter_n=%d inter_mean_us=%.3f\n",
               tag, size, G, 24 * G, 8 * G,
               intra_n, intra_n ? 1e6 * intra_sum / intra_n : -1.0,
               inter_n, inter_n ? 1e6 * inter_sum / inter_n : -1.0);

    free(out); free(back); free(hosts);
    MPI_Finalize();
    return 0;
}
