# Resultados T4 - Bellman-Ford em grade (fases paralelas)

Arquivos: coletiva=bf-coletiva-48707.out, forte=bf-forte-48703.out, ht=bf-ht-48706.out, serial=bf-serial-48702.out

Grade 2048x2048, pesos 1..9, semente 12345; referencia: iters=4116 soma=25533316319 max=11429 poscheck=12480118783579651

Sequencial: mediana T1 = 38.131 s (min 38.118, max 38.185, 10 execucoes); s = (setup+final)/total = 0.00269  (setup 0.0858 s, final 0.0168 s)

Equivalencia: 220 execucoes conferidas contra a sequencial (iters, soma, max, poscheck): 0 divergentes.

## Speed-up e eficiencia (forte, mediana de cada P)

| P | nos | T(P) s | min-max s | S=T1/T | E=S/P | Amdahl S | E Amdahl |
|--:|--:|--:|--:|--:|--:|--:|--:|
| 1 | 1 | 37.998 | 37.604-38.103 | 1.00 | 1.004 | 1.00 | 1.000 |
| 2 | 1 | 27.813 | 27.699-27.992 | 1.37 | 0.685 | 1.99 | 0.997 |
| 4 | 1 | 21.198 | 21.181-21.237 | 1.80 | 0.450 | 3.97 | 0.992 |
| 8 | 1 | 13.788 | 13.742-13.831 | 2.77 | 0.346 | 7.85 | 0.982 |
| 16 | 2 | 6.734 | 6.658-6.788 | 5.66 | 0.354 | 15.38 | 0.961 |
| 32 | 4 | 6.497 | 6.457-6.544 | 5.87 | 0.183 | 29.54 | 0.923 |
| 64 | 4 | 6.700 | 6.645-6.733 | 5.69 | 0.089 | 54.73 | 0.855 |

## Divisao do tempo por fase (media entre processos; mediana das execucoes)

| P | iters | comp s | verif. media s | verif. MIN s | espera (media-min) s | troca s | outros s | %comp | %verif | %troca | min verif/iter us | troca/iter us |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 1 | 4116 | 37.880 | 0.009 | 0.009 | 0.000 | 0.003 | 0.106 | 99.7 | 0.0 | 0.0 | 2.2 | 0.7 |
| 2 | 4116 | 19.275 | 8.323 | 7.618 | 0.705 | 0.162 | 0.053 | 69.3 | 29.9 | 0.6 | 1850.8 | 39.4 |
| 4 | 4116 | 13.861 | 7.126 | 6.443 | 0.683 | 0.178 | 0.033 | 65.4 | 33.6 | 0.8 | 1565.4 | 43.3 |
| 8 | 4116 | 7.888 | 5.724 | 4.928 | 0.796 | 0.163 | 0.013 | 57.2 | 41.5 | 1.2 | 1197.2 | 39.7 |
| 16 | 4116 | 3.126 | 3.269 | 2.414 | 0.855 | 0.325 | 0.015 | 46.4 | 48.5 | 4.8 | 586.5 | 78.8 |
| 32 | 4116 | 1.229 | 4.695 | 0.249 | 4.447 | 0.568 | 0.005 | 18.9 | 72.3 | 8.7 | 60.4 | 138.0 |
| 64 | 4116 | 1.516 | 4.702 | 0.336 | 4.366 | 0.464 | 0.018 | 22.6 | 70.2 | 6.9 | 81.6 | 112.8 |

Desbalanceamento da fase 1 (comp_max / comp_mean): P=1: 1.00, P=2: 1.04, P=4: 1.05, P=8: 1.10, P=16: 1.15, P=32: 1.16, P=64: 1.16

## Coletiva da verificacao: MPI_Allreduce x P MPI_Bcast (mediana)

| P | coletiva | T(P) s | verif. MIN s | verif. MIN/iter us | verif. media s |
|--:|--|--:|--:|--:|--:|
| 2 | allreduce | 27.883 | 7.623 | 1852.1 | 8.346 |
| 2 | bcast | 27.966 | 7.647 | 1857.8 | 8.389 |
| 8 | allreduce | 13.810 | 4.952 | 1203.0 | 5.728 |
| 8 | bcast | 13.836 | 4.966 | 1206.5 | 5.770 |
| 16 | allreduce | 6.713 | 2.444 | 593.9 | 3.235 |
| 16 | bcast | 8.217 | 3.811 | 926.0 | 4.574 |
| 32 | allreduce | 6.502 | 0.253 | 61.4 | 4.705 |
| 32 | bcast | 11.664 | 5.050 | 1227.0 | 9.604 |
| 64 | allreduce | 6.677 | 0.318 | 77.2 | 4.687 |
| 64 | bcast | 18.246 | 11.700 | 2842.5 | 16.117 |

## Efeito do HT: mesmo P, com e sem HT (mediana)

| P | nos | proc/no | HT | T(P) s | comp s | verif. media s | troca s |
|--:|--:|--:|--|--:|--:|--:|--:|
| 16 | 1 | 16 | sim | 15.038 | 8.141 | 6.646 | 0.243 |
| 16 | 2 | 8 | nao | 6.749 | 3.146 | 3.250 | 0.322 |
| 32 | 2 | 16 | sim | 7.054 | 3.205 | 3.531 | 0.312 |
| 32 | 4 | 8 | nao | 6.503 | 1.229 | 4.708 | 0.569 |

