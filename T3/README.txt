T3: Divisão e conquista com MPI
Pedro Turik Firmino e Eduardo Pinto Kumiechick

relatorio.pdf        análise dos resultados e código
codigo/              sequencial.c, paralelo.c (versão original), balanceado.c, Makefile
slurm/               scripts sbatch usados (nós atlantica15 e atlantica16, exclusivos)
saidas/              saídas do Slurm com os tempos brutos (10 repetições por configuração)
saidas/isend/        versão balanceada com o MPI_Isend de Radenski (comparação citada no relatório)
analise/analisa.py   lê saidas/*.out e gera resultados.json (tabelas) e figura.svg

Para reproduzir, no cluster Atlântica (diretório com o código e os scripts):
    make
    sbatch sequencial.slurm      # T1 e T1 delta, em um nó
    sbatch original.slurm        # versão original, P = 1, 3, 7, 15, 31
    sbatch balanceada.slurm      # versão balanceada, P = 2, 4, 8, 16, 32, 31
    sbatch escalonador.slurm     # versão original, P = 63 a 1023, yield 0 e 1
e depois, com as saídas em saidas/:
    python3 analise/analisa.py
