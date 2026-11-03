#!/usr/bin/env python3
"""gera_relatorio.py - monta o PDF do T2 a partir das saidas do Slurm (usa analisa.parse).
Uso: python3 gera_relatorio.py   (na pasta com analisa.py, speedup.png, eficiencia.png e os .out)
Os marcadores vermelhos [L?] / TAG_? precisam ser preenchidos com as linhas/tags de mestre_escravo.c."""
from statistics import median
from collections import defaultdict
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import cm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_JUSTIFY, TA_CENTER
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Table,
                                TableStyle, Image, FrameBreak, NextPageTemplate, KeepTogether)
from analisa import parse

LIB = "/usr/share/fonts/truetype/liberation/"
for n, f in (("Serif", "LiberationSerif-Regular"), ("Serif-B", "LiberationSerif-Bold"),
             ("Serif-I", "LiberationSerif-Italic"), ("Serif-BI", "LiberationSerif-BoldItalic"),
             ("Mono", "LiberationMono-Regular")):
    pdfmetrics.registerFont(TTFont(n, LIB + f + ".ttf"))
pdfmetrics.registerFontFamily("Serif", normal="Serif", bold="Serif-B", italic="Serif-I", boldItalic="Serif-BI")

# ------------------------------------------------------------------ dados
runs, pings, tts = parse(["nq-serial-41805.out", "nq-gran-41803.out", "nq-forte-41823.out", "nq-fraca-41824.out"])
fm = lambda x, n=4: f"{x:.{n}f}".replace(".", ",")
def ms(xs): return min(xs), median(xs), max(xs)
ser = [float(r["time"]) for r in runs if r["version"] == "seq" and r["timed"] == "0" and r["reps"] == "1"]
T1 = median(ser)
mpi = [r for r in runs if r["version"] == "mpi"]
by = lambda t: [r for r in mpi if r["tag"] == t]
ntref = int([r for r in runs if r["version"] == "seq"][0]["ntasks"])
def per_p(tag):
    d = defaultdict(list); nt = {}
    for r in by(tag):
        d[int(r["procs"])].append(float(r["time"])); nt[int(r["procs"])] = int(r["ntasks"])
    return d, nt
forte, _ = per_p("forte"); fraca, wnt = per_p("fraca")
thou = lambda n: f"{n:,}".replace(",", ".")

rows1 = [["P", "mediana [mín–máx] (s)", "S", "E", "S/(P−1)", "tarefas (×ref.)", "mediana [mín–máx] (s)", "E fraca", "teto (P−1)/P"]]
for P in sorted(forte):
    a, b, c = ms(forte[P]); S = T1 / b
    x, y, z = ms(fraca[P])
    rows1.append([P, f"{fm(b)} [{fm(a)}–{fm(c)}]", fm(S, 2), fm(S / P, 3), fm(S / (P - 1), 3),
                  f"{thou(wnt[P])} (×{wnt[P] // ntref})", f"{fm(y)} [{fm(x)}–{fm(z)}]", fm(T1 / y, 3), fm((P - 1) / P, 3)])

def grp(tag, key):
    g = defaultdict(list)
    for r in by(tag): g[int(r[key])].append(r)
    return g
def row2(label, rs):
    a, b, c = ms([float(r["time"]) for r in rs]); f = lambda n: median(float(r[n]) for r in rs)
    return [label, thou(int(rs[0]["nchunks"])), f"{fm(b)} [{fm(a)}–{fm(c)}]", fm(f("imbalance"), 3),
            fm(f("tail") * 1000, 1), fm(f("master_util"), 3)], b
gg, pp = grp("gran", "g"), grp("prof", "depth")
rows2 = [["variante", "msgs", "mediana [mín–máx] (s)", "desb.", "cauda (ms)", "mestre"]]
for g in (1, 4, 8, 16, 64, 256, 1024):
    r, _ = row2(f"G = {g}" + (" (adot.)" if g == 8 else ""), gg[g]); rows2.append(r)
for d in (2, 3, 5, 6):
    r, _ = row2(f"d = {d}", pp[d]); rows2.append(r)

rs = sorted(gg[8], key=lambda r: float(r["time"]))[len(gg[8]) // 2]
nodes = defaultdict(list)
for s in rs["slaves"]: nodes[s["host"]].append(s)
rows3 = [["nó", "escr.", "tarefas (mín–máx; média)", "ocupado (s)", "ocioso (ms, med.)", "ms/ tarefa"]]
for h, ss in sorted(nodes.items()):
    t = [int(s["tasks"]) for s in ss]; b = [float(s["busy"]) for s in ss]; i = [float(s["idle"]) * 1000 for s in ss]
    rows3.append([h, len(ss), f"{min(t)}–{max(t)}; {fm(sum(t) / len(t), 0)}", f"{fm(min(b), 3)}–{fm(max(b), 3)}",
                  fm(median(i), 1), fm(sum(b) / sum(t) * 1000, 3)])
print(rows1, rows2, rows3, sep="\n")

# ------------------------------------------------------------------ estilos
body = ParagraphStyle("b", fontName="Serif", fontSize=10, leading=11.7, alignment=TA_JUSTIFY, spaceAfter=2.6)
h2 = ParagraphStyle("h", parent=body, fontName="Serif-B", fontSize=10.8, leading=12.4, spaceBefore=3, spaceAfter=1.5, alignment=0)
title = ParagraphStyle("t", parent=body, fontName="Serif-B", fontSize=14, leading=16.5, alignment=TA_CENTER, spaceAfter=1)
auth = ParagraphStyle("a", parent=body, fontSize=10, alignment=TA_CENTER, spaceAfter=0)
note = ParagraphStyle("n", parent=body, fontSize=8.6, leading=10, alignment=TA_CENTER, spaceAfter=3)
cap = ParagraphStyle("c", parent=body, fontName="Serif", fontSize=8.4, leading=9.6, spaceBefore=2, spaceAfter=3.5)
RED = lambda s: f'<font color="#C00000"><b>{s}</b></font>'
M = lambda s: f'<font name="Mono" size="8.4">{s}</font>'
P_ = lambda s, st=body: Paragraph(s, st)
L = RED("[L?]")

def table(data, widths, fs=7.3, bold_row=None):
    t = Table([[Paragraph(str(c), ParagraphStyle("tc", fontName="Serif-B" if i == 0 else "Serif", fontSize=fs,
              leading=fs + 1.3, alignment=TA_CENTER)) for c in r] for i, r in enumerate(data)], colWidths=widths)
    st = [("LINEABOVE", (0, 0), (-1, 0), 0.7, colors.black), ("LINEBELOW", (0, 0), (-1, 0), 0.4, colors.black),
          ("LINEBELOW", (0, -1), (-1, -1), 0.7, colors.black), ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
          ("TOPPADDING", (0, 0), (-1, -1), 1.0), ("BOTTOMPADDING", (0, 0), (-1, -1), 1.0),
          ("LEFTPADDING", (0, 0), (-1, -1), 1.5), ("RIGHTPADDING", (0, 0), (-1, -1), 1.5)]
    if bold_row: st.append(("BACKGROUND", (0, bold_row), (-1, bold_row), colors.Color(.92, .92, .92)))
    t.setStyle(TableStyle(st)); return t

# ------------------------------------------------------------------ texto
S = []
S += [P_("Trabalho 2: N-Rainhas mestre/escravo com MPI", title),
      P_("Pedro Turik Firmino e Eduardo Pinto Kumiechick", auth),
      P_("Código, scripts e saídas brutas do Slurm no .zip enviado junto (README.md); dados citados em "
         f"{M('results/slurm/')}.", note)]
W = 7.6 * cm
img = Table([[Image("speedup.png", W, W * 0.8), Image("eficiencia.png", W, W * 0.8)]], colWidths=[9 * cm, 9 * cm])
img.setStyle(TableStyle([("ALIGN", (0, 0), (-1, -1), "CENTER"), ("TOPPADDING", (0, 0), (-1, -1), 0), ("BOTTOMPADDING", (0, 0), (-1, -1), 0)]))
S += [img, P_("<b>Figura 1:</b> (a) speed-up da escalabilidade forte com a reta ideal (faixa = mín–máx de 10 execuções); "
              "(b) eficiência da forte (S/P) e da fraca (T1/T<sub>P</sub>), com o teto (P−1)/P de um mestre que não calcula. "
              "N = 16, d = 4, G = 8, atlantica01+03.", cap)]
S += [P_("<b>Tabela 1:</b> Forte e fraca, 10 execuções por configuração. T1 = " + fm(T1) + f" s [{fm(min(ser))}–{fm(max(ser))}]. "
         "Fraca: P réplicas de N = 16 (−r P); o trabalho cresce na proporção certa (tarefas ÷ " + thou(ntref) + " = P). "
         "S/(P−1): speed-up por escravo.", cap),
      table(rows1, [0.8*cm, 3.3*cm, 0.9*cm, 1.0*cm, 1.4*cm, 2.7*cm, 3.3*cm, 1.2*cm, 1.6*cm]),
      FrameBreak()]

S += [P_("1. Modelagem", h2),
 P_("O problema é o do T1: contar as soluções das N-Rainhas por backtracking com bitmask. Uma <b>tarefa</b> é a subárvore que resta "
    "depois de fixadas as rainhas das d = 4 primeiras linhas. Com N = 16 são 19.688 tarefas independentes, de custo médio 824,9 µs "
    "(mín. 165,9 µs, máx. 1.875,9 µs, máx./média = 2,27; sequencial com −v), muito mais numerosas que os 31 escravos. "
    "O mestre (rank 0) monta a lista L de subárvores antes da região medida; o saco é L repetida R vezes (R = 1 na referência e na forte, "
    "R = P na fraca) e a tarefa i é L[i mod nsub] (" + M("mestre_escravo.c:126-129") + ", " + M("serial.c:65-67") + "). "
    "Cada mensagem leva G tarefas consecutivas, com G lido da linha de comando (" + M("-g") + ", " + M("mestre_escravo.c:93") + "): "
    "24·G bytes na ida e 8·G na volta (contagens), tamanhos que o " + M("pingpong.c") + " reproduz."),
 P_("<b>Protocolo</b> (tags no " + M("enum") + ", " + M("mestre_escravo.c:47-51") + "). Cada escravo começa enviando um pedido vazio, " + M("TAG_REQUEST") + " (" + M(":281") + "); "
    "o resultado do lote, " + M("TAG_RESULT") + " (" + M(":301") + "), vale como pedido do seguinte. O mestre recebe com " + M("MPI_ANY_SOURCE") + " (" + M(":152") + ") e atende quem ficar pronto primeiro, "
    "enviando o lote com " + M("TAG_WORK") + " (" + M(":181") + "). Ele guarda a 1ª tarefa do lote de cada escravo (" + M("cstart[src]") + ", " + M(":179") + ") e grava o resultado em " +
    M("results[cstart[src]]") + " (" + M(":163") + "), a posição de origem no saco, o que o checksum sensível à posição (" + M("poscheck") + ", " + M("nqueens.h:143") + ") confirma. "
    "Com o saco vazio, o mestre responde com " + M("TAG_STOP") + " (" + M(":186") + "), e o escravo sai do laço (" + M(":287") + "); o último lote pode ser menor que G. "
    "Toda execução imprime " + M("solutions") + " e " + M("poscheck") + "; o " + M("analisa.py") + " conferiu 201 execuções contra a sequencial: 0 divergentes."),
 P_("2. Ambiente e metodologia", h2),
 P_("Cluster Atlântica, nós atlantica01 e atlantica03 em todos os experimentos paralelos (T1 em atlantica01), com " + M("--exclusive") + " e " + M("sbatch") +
    ". Cada nó tem 2 Xeon E5520 (2,27 GHz) de 4 núcleos com HT, ou seja, <b>8 núcleos físicos e 16 threads</b> (" + M("lscpu") +
    "), e não 16 e 32 como supõe o enunciado. Com P processos, P/2 vão em cada nó, em blocos (" + M("--ntasks-per-node=P/2 --distribution=block:block") +
    "): os ranks 0..P/2−1 ficam em atlantica01, com o mestre, e o resto em atlantica03; até P = 16 há 1 processo por núcleo físico (" +
    M("--hint=nomultithread --cpu-bind=cores") + ") e P = 32 ocupa as 16 threads de cada nó (HT). Mesmo P = 2 cruza nós. "
    "gcc 9.4.0 e Open MPI 4.1.1, com " + M("-O3 -Wall -Wextra -std=gnu11") + " nas duas versões. Região medida: " + M("MPI_Wtime()") +
    " no mestre, do início da distribuição até o último resultado; a montagem da lista fica fora nas duas versões. "
    "Referência: N = 16, d = 4, 1 réplica; T1 é a mediana de 10 execuções (" + fm(T1) + " s). Todos os experimentos, inclusive G e d, têm 10 repetições. "
    "Repetimos a forte e a fraca em atlantica05+06 (jobs 41808 e 41809): as medianas diferem em até 0,7 % das de 01+03."),
 P_("3. Granularidade e balanceamento", h2),
 P_("<b>Computação × comunicação.</b> Uma tarefa custa 824,9 µs, e a ida e volta de uma mensagem de G = 1 (24 + 8 B) custa 9,4 µs no nó e 88,2 µs entre nós "
    "(razões 87 e 9,4). Com G = 8 (192 + 64 B), o lote custa 6,60 ms contra 9,7 µs e 94,9 µs: razão de 677 no nó e 69,5 entre nós."),
 P_("<b>Efeito de G e d</b> (Tabela 2, P = 32). G = 8 é o menor valor do platô G = 8–16 (0,8613 e 0,8626 s, faixas sobrepostas) e tem a menor cauda (5,5 contra 12,2 ms). "
    "G menores pagam a latência: G = 1 custa +3,8 % (19.688 mensagens; mestre 11 % ocupado). G maiores pagam o fim do saco: +2,4 % com 64, +15 % com 256 "
    "(cauda de 0,28 s) e 3,8× com 1024, que dá só 20 mensagens para 31 escravos (11 ficam sem trabalho e o tempo é o do lote mais pesado). "
    "A cauda fica abaixo do tempo de um lote (G × 1,34 ms = 10,7 ms para G = 8). Tarefas menores (d = 5) custam +3,6 % e d = 6, +52 % "
    "(104.852 mensagens, mestre 38 % ocupado); maiores (d = 3), +2,3 %, e d = 2 dá só 210 tarefas e 2,6× o tempo."),
 ]
S += [KeepTogether([P_("<b>Tabela 2:</b> Granularidade, P = 32, 10 execuções. G: tarefas por mensagem (d = 4); d: profundidade de corte (G = 8). "
         "Desb.: ocupado máx./médio dos escravos; cauda: último término − primeiro; mestre: fração do tempo processando mensagens.", cap),
         table(rows2, [1.9*cm, 1.0*cm, 3.0*cm, 0.9*cm, 1.1*cm, 0.9*cm])])]
S += [Spacer(1, 3), P_(
 "<b>Balanceamento.</b> Na execução de tempo mediano com G = 8 (Tabela 3), os escravos receberam 608 a 688 tarefas, ficaram ocupados de 0,844 a 0,859 s "
 "(desbalanceamento 1,009) e terminaram entre 0,856 e 0,861 s: a cauda é de 5,6 ms, 0,65 % do tempo. O saco dinâmico absorve a diferença: os escravos de "
 "atlantica01 fizeram 3 % mais tarefas que os de atlantica03, que esperaram mais o mestre (mediana de 11,7 ms de ociosidade contra 1,6 ms); "
 "isso é da ordem de 80 lotes × 85 µs = 6,8 ms de latência extra entre nós."),
 KeepTogether([P_("<b>Tabela 3:</b> Por escravo, P = 32, G = 8, execução de tempo mediano (uma execução; os 31 escravos estão em tabelas.md). "
         "Ocupado = tempo calculando; ms/tarefa = ocupado ÷ tarefas.", cap), table(rows3, [1.7*cm, 0.8*cm, 2.3*cm, 1.5*cm, 1.3*cm, 1.1*cm])]),
 P_("4. Análise dos resultados", h2),
 P_("O speed-up chega a 18,9 com 32 processos (E = 0,59) e sai da ideal em duas etapas (Figura 1, Tabela 1). <b>Núcleo do mestre.</b> O mestre não calcula, "
    "então S ≤ P−1 e E ≤ (P−1)/P. Dividindo por P−1, o speed-up por escravo fica em 0,930; 0,934; 0,895 e 0,891 para P = 2 a 16 e cai a 0,610 em P = 32: "
    "até P = 16 a perda é quase toda o núcleo que o mestre ocupa (E = 0,465 contra o teto 0,5 em P = 2), e só P = 32 cai de fato. "
    "<b>Mestre como gargalo:</b> descartado, pois ele gasta 6,0 µs por mensagem e fica 1,7 % ocupado com G = 8 (Tabela 2); só com d = 6 ele chega a 38 %."),
 P_("<b>HT.</b> Em P = 32 cada núcleo físico roda 2 processos, e o custo por tarefa medido nos escravos sobe a 1,34 ms (Tabela 3), 1,62× os 0,825 ms da sequencial. "
    "Isso prevê T = 19.688 × 1,34 ms ÷ 31 = 0,851 s, contra 0,859 s medidos (a diferença de 0,9 % é a cauda e a espera por mensagens). Dobrar os processos de 16 para 32 "
    "reduz o tempo só 1,41× (1,215 para 0,859 s), e na fraca, com 2× os processos, o tempo sobe 1,43× (19,2 para 27,5 s): o HT rende cerca de 2/1,62 = 1,23 núcleo físico, ou ≈ 1,38 se descontarmos os ≈ 1,12× de custo que já aparecem sem HT em P = 16 (inferido de S/(P−1), não medido por tarefa)."),
 P_("<b>Comunicação.</b> A ida e volta custa 9,7 µs no nó e 94,9 µs entre nós (10×), mas pesa pouco: os escravos de atlantica03 passam ≈ 1,4 % do tempo ociosos "
    "(11,7 de 859 ms), e em P = 2 as 2.461 mensagens custariam ≈ 0,23 s (1,3 %) dos 17,46 s. Isso não explica a saturação, e a rede não é o limite a G = 8. "
    "<b>Fim do saco:</b> a cauda é de 0,65 % do tempo em P = 32."),
 P_("<b>Fraca contra forte.</b> As eficiências coincidem em todos os P (forte/fraca: 0,465/0,465; 0,700/0,700; 0,783/0,782; 0,836/0,844; 0,591/0,590), "
    "então a fraca não se sustenta melhor. As perdas, o núcleo do mestre e o HT, não dependem do tamanho do problema, e a cauda, que diminuiria em termos relativos, "
    "já é de 0,65 %. A fraca aumenta as réplicas, mas não o problema em si."),
 P_("5. Limites da medição", h2),
 P_("(i) T1 = 16,2 s fica abaixo da faixa de 30 a 60 s do enunciado (N = 17 dá 113,9 s); as execuções paralelas de P = 32 duram 0,86 s. "
    "(ii) P = 64 não foi medido: seriam 32 processos por nó de 16 threads, 2 por thread, e a execução levou horas; o ponto de HT deste cluster é P = 32. "
    "(iii) O custo por tarefa só foi registrado em P = 32 (−v desligado nas demais), e a perda de 0,89 em P = 8 e 16 (e 7,5 % em P = 2 sobre T1, mais que a comunicação) "
    "está sem causa medida; frequência, NUMA ou o código de recepção são hipóteses não testadas. "
    "(iv) Dentro × entre nós vem do " + M("pingpong.c") + " (15 e 16 pares, 5.000 trocas por par, job 41803) e da ociosidade, e não de uma execução completa dentro de um só nó. "
    "(v) A Tabela 3 é de uma execução. (vi) A rede entre nós não é controlada."),
 P_("6. Uso de ferramentas de IA", h2),
 P_("Usamos o Claude (Anthropic, chat) para revisar o protocolo contra o enunciado, interpretar as saídas do " + M("analisa.py") + " e redigir este relatório. "
    "Tabelas e figuras vêm do " + M("analisa.py") + " sobre as saídas brutas do Slurm. " + RED("[Completar: IA usada no código-fonte, se houve.]")),
]

# ------------------------------------------------------------------ documento
Wp, Hp = A4; m = 1.5 * cm; gap = 0.6 * cm; cw = (Wp - 2 * m - gap) / 2; H1 = 12.3 * cm
doc = BaseDocTemplate("/mnt/user-data/outputs/relatorio_T2.pdf", pagesize=A4, leftMargin=m, rightMargin=m, topMargin=m, bottomMargin=m,
                      title="T2 - N-Rainhas mestre/escravo com MPI", author="Pedro Turik Firmino; Eduardo Pinto Kumiechick")
top = Frame(m, Hp - m - H1, Wp - 2 * m, H1, id="top", leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)
c1 = Frame(m, m, cw, Hp - 2 * m - H1, id="c1", leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)
c2 = Frame(m + cw + gap, m, cw, Hp - 2 * m - H1, id="c2", leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)
d1 = Frame(m, m, cw, Hp - 2 * m, id="d1", leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)
d2 = Frame(m + cw + gap, m, cw, Hp - 2 * m, id="d2", leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)
doc.addPageTemplates([PageTemplate("p1", [top, c1, c2]), PageTemplate("p2", [d1, d2])])
doc.build([NextPageTemplate("p2")] + S)
