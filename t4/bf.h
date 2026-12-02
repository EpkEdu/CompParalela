/* bf.h - Bellman-Ford em grade com pesos inteiros: nucleo compartilhado pela
 * versao sequencial (serial.c) e pela MPI (fases_bf.c).
 *
 * Problema: grade R x C; entrar na celula (i,j) custa w(i,j) em [1,W]; a fonte
 * e a celula (0,0). dist(i,j) = custo minimo de (0,0) ate (i,j) por caminhos de
 * 4 vizinhos. Metodo: Bellman-Ford SINCRONO (Jacobi): a cada iteracao
 *     novo(i,j) = min( ant(i,j), w(i,j) + min(ant dos 4 vizinhos) )
 * lendo so valores da iteracao anterior. Para quando NENHUMA distancia mudou;
 * o numero de iteracoes (incluindo a ultima, sem mudanca) depende dos pesos.
 *
 * Otimizacao exata (igual nas duas versoes): uma linha so pode mudar se ela
 * ou uma linha vizinha mudou na iteracao anterior; as demais sao puladas.
 */
#ifndef BF_H
#define BF_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define INF 0x3FFFFFFFu            /* INF + w nao estoura uint32_t */

typedef uint32_t dist_t;

/* Peso da celula (i,j): funcao so da posicao e da semente, entao cada processo
 * gera a sua faixa sem comunicar e a grade e identica em qualquer P. */
static inline uint64_t mix64(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

static inline uint8_t peso(uint64_t seed, long i, long j, long C, int W)
{
    return (uint8_t)(1 + mix64(seed ^ mix64((uint64_t)(i * C + j))) % (uint64_t)W);
}

/* Gera os pesos das linhas globais [g0, g0+n) em w[n*C]. */
static inline void gera_pesos(uint8_t *w, long g0, long n, long C, int W, uint64_t seed)
{
    for (long i = 0; i < n; i++)
        for (long j = 0; j < C; j++)
            w[i * C + j] = peso(seed, g0 + i, j, C, W);
}

static inline dist_t dmin(dist_t a, dist_t b) { return a < b ? a : b; }

/* Relaxa UMA linha: out = novo valor, cur = linha antes, up/dn = linhas
 * vizinhas (da iteracao anterior), w = pesos da linha. Devolve 1 se algum valor
 * mudou. O laco interno nao tem desvios: o compilador o vetoriza em -O3. */
static inline int relax_row(dist_t *restrict out, const dist_t *restrict cur,
                            const dist_t *restrict up, const dist_t *restrict dn,
                            const uint8_t *restrict w, long C)
{
    dist_t chg = 0;
    for (long j = 0; j < C; j++) {
        dist_t m = dmin(up[j], dn[j]);
        if (j > 0)     m = dmin(m, cur[j - 1]);
        if (j < C - 1) m = dmin(m, cur[j + 1]);
        dist_t v = cur[j], c = m + w[j];
        dist_t nv = c < v ? c : v;
        out[j] = nv;
        chg |= (nv ^ v);
    }
    return chg != 0;
}

/* Resumo do resultado (igual em qualquer P): soma, maximo e soma ponderada pela
 * posicao (detecta valor certo em lugar errado). Aritmetica mod 2^64. */
typedef struct { uint64_t sum, pos, maxd; } resumo_t;

static inline void resumo_linha(resumo_t *r, const dist_t *d, long gi, long C)
{
    for (long j = 0; j < C; j++) {
        uint64_t v = d[j];
        r->sum += v;
        r->pos += (((uint64_t)(gi * C + j)) % 1000003u + 1u) * v;
        if (v > r->maxd) r->maxd = v;
    }
}
#endif
