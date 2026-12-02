/*
 * T3: ordenação por divisão e conquista com MPI, versão original (Figura 1).
 *
 * Um único executável (SPMD). Os processos formam uma árvore binária numerada
 * como um heap: o pai do rank r é (r-1)/2 e os filhos são 2r+1 e 2r+2. Quem
 * recebe um pedaço maior que delta divide: manda as duas metades aos filhos,
 * espera os dois de volta e intercala. Quem recebe um pedaço de até delta
 * elementos é folha: ordena com o Bubble Sort. Só as folhas conquistam.
 *
 * Uso: srun -n P ./paralelo n delta
 *      com P = 2^k - 1 processos e delta = ceil(2n / (P+1)), para que a árvore
 *      ocupe exatamente os P processos ((P+1)/2 folhas).
 *
 * Saída: tempo da região medida, verificação e, por nível da árvore, o tempo
 * que os processos passaram ordenando ou intercalando (carga de cada nível).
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

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);

    int my_rank, num_procs;
    MPI_Comm_rank(MPI_COMM_WORLD, &my_rank);
    MPI_Comm_size(MPI_COMM_WORLD, &num_procs);

    if (argc != 3) {
        if (my_rank == 0)
            fprintf(stderr, "uso: %s n delta\n", argv[0]);
        MPI_Finalize();
        return 1;
    }
    int n = atoi(argv[1]);              /* tamanho do vetor */
    int delta = atoi(argv[2]);          /* até delta elementos: conquista */

    /* Lugar na árvore: tudo sai do rank. */
    int pai = (my_rank - 1) / 2;
    int filho_esq = 2 * my_rank + 1;
    int filho_dir = 2 * my_rank + 2;

    int *vetor, tam_vetor;
    double t_inicio = 0.0;

    /* Recebo o vetor do pai (ou, na raiz, gero o vetor). */
    if (my_rank != 0) {
        MPI_Status status;
        MPI_Probe(pai, 0, MPI_COMM_WORLD, &status);         /* espero a mensagem do pai */
        MPI_Get_count(&status, MPI_INT, &tam_vetor);        /* o tamanho vem na mensagem */
        vetor = malloc((size_t)tam_vetor * sizeof(int));
        MPI_Recv(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    } else {
        tam_vetor = n;
        vetor = malloc((size_t)n * sizeof(int));
        for (int i = 0; i < n; i++)     /* ordem decrescente, fora da região medida */
            vetor[i] = n - i;
        t_inicio = MPI_Wtime();         /* início da região medida */
    }

    /* Dividir ou conquistar? */
    double t_ocupado;                   /* tempo ordenando ou intercalando */
    if (tam_vetor <= delta) {
        double t0 = MPI_Wtime();
        bubble_sort(vetor, tam_vetor);  /* conquisto */
        t_ocupado = MPI_Wtime() - t0;
    } else {
        if (filho_dir >= num_procs) {   /* delta pequeno demais para P processos */
            fprintf(stderr, "rank %d: %d > delta e sem filhos\n", my_rank, tam_vetor);
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
        int meio = tam_vetor / 2;       /* divido: as duas metades saem antes de esperar */
        MPI_Send(&vetor[0], meio, MPI_INT, filho_esq, 0, MPI_COMM_WORLD);
        MPI_Send(&vetor[meio], tam_vetor - meio, MPI_INT, filho_dir, 0, MPI_COMM_WORLD);
        MPI_Recv(&vetor[0], meio, MPI_INT, filho_esq, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Recv(&vetor[meio], tam_vetor - meio, MPI_INT, filho_dir, 0, MPI_COMM_WORLD,
                 MPI_STATUS_IGNORE);
        int *aux = malloc((size_t)tam_vetor * sizeof(int));
        double t0 = MPI_Wtime();
        intercala(vetor, tam_vetor, aux);
        t_ocupado = MPI_Wtime() - t0;
        free(aux);
    }

    /* Devolvo ao pai (ou, na raiz, fecho a medição e verifico). */
    if (my_rank != 0) {
        MPI_Send(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD);
    } else {
        double t_fim = MPI_Wtime();     /* fim da região medida */
        long long erros = 0;            /* tem de ser 1, 2, ..., n, como no sequencial */
        for (int i = 0; i < n; i++)
            if (vetor[i] != i + 1)
                erros++;
        printf("versao=original P=%d n=%d delta=%d tempo=%.6f verificacao=%s\n",
               num_procs, n, delta, t_fim - t_inicio, erros == 0 ? "OK" : "ERRO");
    }

    /* Carga por nível (fora da região medida): a raiz junta tamanho e tempo
     * ocupado de cada processo. O nível d tem os ranks 2^d - 1 a 2^(d+1) - 2. */
    double carga[2] = { tam_vetor, t_ocupado };
    double *cargas = (my_rank == 0) ? malloc(2 * (size_t)num_procs * sizeof(double)) : NULL;
    MPI_Gather(carga, 2, MPI_DOUBLE, cargas, 2, MPI_DOUBLE, 0, MPI_COMM_WORLD);
    if (my_rank == 0) {
        for (int d = 0, ini = 0; ini < num_procs; d++, ini = 2 * ini + 1) {
            int fim = (2 * ini + 1 < num_procs) ? 2 * ini + 1 : num_procs;
            double soma = 0.0, min = cargas[2 * ini + 1], max = min;
            for (int r = ini; r < fim; r++) {
                double t = cargas[2 * r + 1];
                soma += t;
                if (t < min) min = t;
                if (t > max) max = t;
            }
            printf("nivel=%d processos=%d tam=%.0f ocupado_min=%.6f ocupado_med=%.6f "
                   "ocupado_max=%.6f\n", d, fim - ini, cargas[2 * ini], min,
                   soma / (fim - ini), max);
        }
        free(cargas);
    }

    free(vetor);
    MPI_Finalize();
    return 0;
}
