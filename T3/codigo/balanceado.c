/*
 * T3: ordenação por divisão e conquista com MPI, versão balanceada.
 *
 * Adaptado de mpi_mergesort.c, de Atanas Radenski (2011, licença GPL v2),
 * https://github.com/gary-funck/parallel-merge-sort/ , descrito no artigo
 * "Shared Memory, Message Passing, and Hybrid Merge Sorts for Standalone and
 * Clustered SMPs" (PDPTA'11). Mudanças do grupo: as folhas ordenam com o
 * Bubble Sort, o vetor começa em ordem decrescente, o tempo é medido com
 * MPI_Wtime() na mesma região da versão original, o pai sai do rank (em vez
 * de MPI_ANY_SOURCE), o envio ao ajudante é MPI_Send (motivo em ordena_mpi)
 * e a raiz imprime a verificação e a carga de cada processo.
 *
 * Ao dividir, o processo manda a metade direita a um ajudante e fica com a
 * esquerda, que continua dividindo enquanto houver ajudantes: os processos
 * internos também conquistam. O ajudante do processo r no nível l da árvore
 * é r + 2^l. Os ranks 0..2^l - 1 já estão na árvore no nível l, e somar 2^l
 * dá a cada um deles um rank novo e diferente: no nível l o número de
 * processos na árvore dobra, de 2^l para 2^(l+1).
 *
 * Uso: srun -n P ./balanceado n
 *      a árvore sai só de P; com P potência de 2 todos ficam com n/P elementos.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

/* Conquista: Bubble Sort com parada antecipada (igual ao sequencial.c). */
void bubble_sort(int *v, int n)
{
    int trocou = 1;
    for (int fim = n - 1; fim > 0 && trocou; fim--) {
        trocou = 0;
        for (int i = 0; i < fim; i++) {
            if (v[i] > v[i + 1]) {
                int t = v[i];
                v[i] = v[i + 1];
                v[i + 1] = t;
                trocou = 1;
            }
        }
    }
}

/* Combinação: intercala v[0, n/2) e v[n/2, n) usando aux (igual ao sequencial.c). */
void intercala(int *v, int n, int *aux)
{
    int meio = n / 2;
    int i = 0, j = meio, k = 0;

    while (i < meio && j < n)
        aux[k++] = (v[i] <= v[j]) ? v[i++] : v[j++];
    while (i < meio)
        aux[k++] = v[i++];
    while (j < n)
        aux[k++] = v[j++];

    memcpy(v, aux, (size_t)n * sizeof(int));
}

int my_rank, num_procs;
int tam_conquistado = 0;                /* elementos que este processo ordenou */
double t_ocupado = 0.0;                 /* tempo ordenando e intercalando */

/* Ordena v[0, n) a partir do nível "nivel" da árvore (mergesort_parallel_mpi). */
void ordena_mpi(int *v, int n, int *aux, int nivel)
{
    int ajudante = my_rank + (1 << nivel);
    if (ajudante >= num_procs) {        /* sem ajudante: conquisto */
        double t0 = MPI_Wtime();
        bubble_sort(v, n);
        t_ocupado += MPI_Wtime() - t0;
        tam_conquistado = n;
        return;
    }
    int meio = n / 2;
    /* A metade direita vai para o ajudante; eu fico com a esquerda.
     * Radenski usa MPI_Isend + MPI_Request_free: o envio começa e a função
     * volta na hora, o pedido é liberado sem esperar, e o buffer v + meio é
     * reaproveitado no MPI_Recv porque o ajudante só responde depois de
     * receber a metade inteira. Mas uma mensagem grande vai em rendezvous, e
     * entre nós (TCP) os dados só avançam quando o remetente chama o MPI; como
     * a próxima chamada vinha só depois do Bubble Sort, o ajudante esperava
     * o pai ordenar a sua metade (com P = 2, nenhum ganho). Com MPI_Send, que
     * volta quando o ajudante, já parado no MPI_Recv, recebeu tudo, os dois
     * ordenam ao mesmo tempo. */
    MPI_Send(v + meio, n - meio, MPI_INT, ajudante, 0, MPI_COMM_WORLD);
    ordena_mpi(v, meio, aux, nivel + 1);
    MPI_Recv(v + meio, n - meio, MPI_INT, ajudante, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    double t0 = MPI_Wtime();
    intercala(v, n, aux);
    t_ocupado += MPI_Wtime() - t0;
}

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &my_rank);
    MPI_Comm_size(MPI_COMM_WORLD, &num_procs);

    if (argc != 2) {
        if (my_rank == 0)
            fprintf(stderr, "uso: %s n\n", argv[0]);
        MPI_Finalize();
        return 1;
    }
    int n = atoi(argv[1]);              /* tamanho do vetor */

    /* Nível em que o rank entra na árvore: o menor l com 2^l > rank. O pai é
     * quem o tem como ajudante naquele nível: rank - 2^(l-1). */
    int nivel = 0;
    while ((1 << nivel) <= my_rank)
        nivel++;
    int pai = (my_rank == 0) ? 0 : my_rank - (1 << (nivel - 1));

    int *vetor, tam_vetor;
    double t_inicio = 0.0;

    if (my_rank != 0) {                 /* recebo a metade que o pai me deu */
        MPI_Status status;
        MPI_Probe(pai, 0, MPI_COMM_WORLD, &status);
        MPI_Get_count(&status, MPI_INT, &tam_vetor);        /* o tamanho vem na mensagem */
        vetor = malloc((size_t)tam_vetor * sizeof(int));
        MPI_Recv(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    } else {                            /* sou a raiz: gero o vetor */
        tam_vetor = n;
        vetor = malloc((size_t)n * sizeof(int));
        for (int i = 0; i < n; i++)     /* ordem decrescente, fora da região medida */
            vetor[i] = n - i;
        t_inicio = MPI_Wtime();         /* início da região medida */
    }

    int *aux = malloc((size_t)tam_vetor * sizeof(int));
    ordena_mpi(vetor, tam_vetor, aux, nivel);

    if (my_rank != 0) {                 /* devolvo ao pai */
        MPI_Send(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD);
    } else {
        double t_fim = MPI_Wtime();     /* fim da região medida */
        long long erros = 0;            /* tem de ser 1, 2, ..., n, como no sequencial */
        for (int i = 0; i < n; i++)
            if (vetor[i] != i + 1)
                erros++;
        printf("versao=balanceada P=%d n=%d tempo=%.6f verificacao=%s\n",
               num_procs, n, t_fim - t_inicio, erros == 0 ? "OK" : "ERRO");
    }

    /* Carga por processo (fora da região medida). */
    double carga[2] = { tam_conquistado, t_ocupado };
    double *cargas = (my_rank == 0) ? malloc(2 * (size_t)num_procs * sizeof(double)) : NULL;
    MPI_Gather(carga, 2, MPI_DOUBLE, cargas, 2, MPI_DOUBLE, 0, MPI_COMM_WORLD);
    if (my_rank == 0) {
        for (int r = 0; r < num_procs; r++)
            printf("rank=%d conquistou=%.0f ocupado=%.6f\n", r, cargas[2 * r],
                   cargas[2 * r + 1]);
        free(cargas);
    }

    free(aux);
    free(vetor);
    MPI_Finalize();
    return 0;
}
