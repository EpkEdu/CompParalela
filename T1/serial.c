/*
 * nqueens_sequential.c
 *
 * Versao sequencial de referencia (T1) do problema das N-Rainhas.
 * Conta o numero total de solucoes para um tabuleiro NxN usando
 * busca por backtracking com representacao em bitmask (colunas e
 * as duas diagonais ocupadas), que e a forma classica e eficiente
 * de resolver o problema.
 *
 * Ideia do algoritmo:
 *   - Processamos o tabuleiro linha por linha (uma rainha por linha,
 *     entao nunca ha conflito de linha).
 *   - "cols"  marca quais colunas ja estao ocupadas.
 *   - "diagL" marca as diagonais "\" ocupadas (desloca 1 bit a cada linha).
 *   - "diagR" marca as diagonais "/" ocupadas (desloca 1 bit no sentido oposto).
 *   - Em cada linha, "available" e o conjunto de colunas ainda livres
 *     (bits em 1). Testamos cada posicao livre, colocamos a rainha,
 *     descemos para a proxima linha, e desfazemos (backtrack).
 *
 * Compilacao (mesmas flags devem ser usadas na versao paralela):
 *   gcc -O3 -Wall -o nqueens_seq nqueens_sequential.c
 *
 * Uso:
 *   ./nqueens_seq N
 *
 * Exemplo:
 *   ./nqueens_seq 17
 *
 * Dica de calibracao (para bater ~30-60s pedidos no enunciado):
 *   Cresca N gradualmente e meca o tempo. Em maquinas atuais, valores
 *   tipicos ficam por volta de N=17 ou N=18, mas isso varia bastante
 *   com o processador -- testem na maquina de voces antes de fixar N.
 *   Como o crescimento e proximo de exponencial, cada unidade a mais
 *   em N pode multiplicar o tempo por vários fatores.
 */

#define _POSIX_C_SOURCE 199309L /* necessario para clock_gettime/CLOCK_MONOTONIC com -std=c11 */

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* Contador global de solucoes encontradas.
 * Na versao sequencial isso e trivial; na versao paralela, este e
 * exatamente o ponto onde reduction (ou atomic) vai entrar. */
static long long solution_count = 0;

/*
 * Busca recursiva por backtracking.
 *
 * n         - tamanho do tabuleiro (N-Rainhas)
 * row       - linha atual sendo preenchida (0-indexado)
 * cols      - bitmask das colunas ja ocupadas
 * diagL     - bitmask das diagonais "\" ja ocupadas
 * diagR     - bitmask das diagonais "/" ja ocupadas
 *
 * "full" e uma mascara com os N bits menos significativos em 1,
 * representando "todas as colunas do tabuleiro".
 */
static void solve(int n, int row, unsigned long long cols,
                   unsigned long long diagL, unsigned long long diagR,
                   unsigned long long full)
{
    if (row == n) {
        /* Todas as N linhas foram preenchidas sem conflito: uma solucao. */
        solution_count++;
        return;
    }

    /* Posicoes disponiveis nesta linha = colunas livres AND livres nas
     * duas diagonais, restrito ao tamanho do tabuleiro (full). */
    unsigned long long occupied = cols | diagL | diagR;
    unsigned long long available = full & ~occupied;

    while (available) {
        /* Extrai o bit menos significativo ainda disponivel:
         * essa e a proxima posicao de coluna a tentar nesta linha. */
        unsigned long long bit = available & (-available);
        available ^= bit; /* remove esse bit do conjunto de disponiveis */

        /* Coloca a rainha em (row, coluna correspondente a 'bit') e desce
         * para a proxima linha, atualizando as mascaras de diagonais:
         * diagL desloca para a esquerda, diagR desloca para a direita,
         * simulando o "arrasto" da diagonal conforme a linha avanca. */
        solve(n, row + 1,
              cols | bit,
              (diagL | bit) << 1,
              (diagR | bit) >> 1,
              full);
        /* Nao precisa "desfazer" explicitamente: cols/diagL/diagR sao
         * passados por valor, entao cada chamada recursiva tem sua
         * propria copia (o backtrack e implicito). */
    }
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Uso: %s N\n", argv[0]);
        fprintf(stderr, "  N: tamanho do tabuleiro (numero de rainhas)\n");
        return 1;
    }

    int n = atoi(argv[1]);
    if (n <= 0 || n > 32) {
        fprintf(stderr, "N deve estar entre 1 e 32.\n");
        return 1;
    }

    unsigned long long full = (n == 64) ? ~0ULL : ((1ULL << n) - 1ULL);

    /* ---- Regiao medida: fase computacional completa ----
     * Conforme o enunciado, o tempo de referencia (T1) deve cobrir
     * exatamente a mesma regiao que sera medida na versao paralela.
     * Aqui, isso e a busca inteira (a chamada a solve() a partir da
     * linha 0 ate encontrar todas as solucoes). Nao ha leitura/escrita
     * de arquivo dentro dessa regiao. */
    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    solve(n, 0, 0ULL, 0ULL, 0ULL, full);

    clock_gettime(CLOCK_MONOTONIC, &t_end);
    /* ---- Fim da regiao medida ---- */

    double elapsed = (t_end.tv_sec - t_start.tv_sec) +
                      (t_end.tv_nsec - t_start.tv_nsec) / 1e9;

    printf("N = %d\n", n);
    printf("Solucoes encontradas: %lld\n", solution_count);
    printf("Tempo sequencial (T1): %.6f s\n", elapsed);

    return 0;
}